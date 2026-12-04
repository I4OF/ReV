# Thor 3 native settings presentation

The Android in-game menu uses the existing Dear ImGui backend and draw path. Its
presentation now matches the launcher palette: paper `#f1f0e7`, ink `#172622`, a
bright green `#a3d65c` focus accent, and translucent charcoal panels. There are no
new game features or renderer settings in this change.

## Layout

The fixed landscape sheet has a cream Settings masthead, a left category rail,
and a separately scrolling right settings panel. The existing three named Thor
profiles appear as tiles. Setting labels sit to the left of their existing
combo or slider; boolean rows have a full-row activation target and an On/Off
value. The native FPS/frame-time display remains in the header. The original
pause and controller guidance is always visible in the footer.

Rows are at least 48 pixels high at 720p and scale proportionally at 1080p.
Multiline category names expand instead of truncating. The existing touch Menu
button keeps its screen area above the settings sheet. A wider scrollbar is
available when touch layout or long content requires scrolling. ImGui continues
to handle controller/keyboard focus and widget editing through the existing
queued input events. The left/right child panels share a navigation scope.

The menu embeds the Roboto Medium font already supplied in the matching ImGui
source tree. Its original Apache 2.0 license and copyright notice are retained
under `rexglue-sdk/thirdparty/imgui/misc/fonts/LICENSE-Roboto.txt` and
`NOTICE-Roboto.txt`, which the APK's recursive license collector includes. The
compressed header can be regenerated using ImGui's
`misc/fonts/binary_to_compressed_c.cpp` and `Roboto-Medium.ttf`. No runtime font
download or additional file permission is needed.

Three fixed text sizes are baked into the existing single font atlas and uploaded
once. The host preview produced a 512×1024 RGBA atlas at 720p and a 1024×1024 atlas
at 1080p. These are font-atlas dimensions, not total game memory measurements.

## Preserved behavior

The category rail changes visibility and layout only. All original setting names,
choices, tooltips, notices, ranges, restart messages, and unsupported-feature
information remain. The existing values and effects of High visuals, Balanced,
and Performance are unchanged. The tile summaries describe those existing caps
and resolutions; they are not measured performance promises.

The following original menu blocks remain byte-for-byte identical to thor2:

- The complete saved-setting key list.
- Settings load/save and requested-value handling.
- `ApplyThorProfile` and `ApplyPreset`.
- `OnEscape`, `SetOpenFromPause`, and fullscreen/test-setting handlers.
- The complete `Frame()` dispatcher, including closed-menu early return, native
  pause/resource ticks, existing touch overlay, notices, and shader preparation
  status.

All existing control bodies retain their exact effects; checkbox calls now use a
presentation wrapper that renders a larger row. The profile, native pause,
resource policy, density, and game-control implementation files match their
inherited source-manifest hashes. RB+B still requests the existing native pause
handshake; closing still returns through `OnEscape`. The UI does not write pause
flags, freeze guest threads, alter resource protection, or start background
animation work while closed.

## Verification and limits

`tests/verify_native_menu_preservation.py` compares the new menu with the unmodified
thor2 `menu.cpp`. It verifies retention of every original string, equality of
combo/slider call signatures and range expressions, unchanged functional blocks,
unchanged control effects, and nine inherited runtime/profile source hashes.

```sh
python3 tests/verify_native_menu_preservation.py /path/to/original/thor2/gtav/src/native/menu.cpp .
```

`tests/native_menu_preview.cpp` compiles the actual Android menu code and matching
ImGui implementation on the host. Deliberate stub services supply local fixture
values without a game or Android runtime. The harness navigates down/up through
all ten categories using the real queued directional-key path, verifies that
rail navigation changes no settings, enters the value panel with Right, activates
the vehicle checkbox using the native A-to-Space mapping, and restores its exact
original cvar effects. It rasterizes the actual `ImDrawData` using the baked font
atlas for visual inspection.

```sh
g++ -std=c++20 -O1 \
  -Itests/native_menu_preview_stubs -Irexglue-sdk/thirdparty/imgui \
  tests/native_menu_preview.cpp \
  rexglue-sdk/thirdparty/imgui/imgui.cpp \
  rexglue-sdk/thirdparty/imgui/imgui_draw.cpp \
  rexglue-sdk/thirdparty/imgui/imgui_tables.cpp \
  rexglue-sdk/thirdparty/imgui/imgui_widgets.cpp \
  -o /tmp/thor-native-menu-preview
/tmp/thor-native-menu-preview 1280 720 0 /tmp/settings.ppm
/tmp/thor-native-menu-preview 1280 720 2 /tmp/advanced.ppm
/tmp/thor-native-menu-preview 1280 720 4 /tmp/textures.ppm
/tmp/thor-native-menu-preview 1920 1080 2 /tmp/advanced-touch.ppm touch
```

All four render/navigation cases and source-preservation checks passed. The build
workflow records the exact transcript in `verification/native-menu-tests.txt` and
the final distributed test results. The first-launch compilation and ARM64 build
checks remain separate from these UI checks.

**Host previews are not device screenshots or gameplay evidence.** The gray
background, zero FPS/frame time, pause acknowledgement, shader status, and setting
values are fixtures. They verify the layout and menu event handling, not a real
game pause, Android input device, GPU presentation, thermal behavior, or target
device performance. The complete source remains necessary for those checks.
