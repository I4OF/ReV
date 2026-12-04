# Thor GTA V Native — experimental Android build

Version: **0.5.0-thor2-experimental**, prepared 27 November 2026.

This is a source-built fork of **andrewnakas/gtav-recomp v0.5.0-android**. It contains the actual native game host, Xbox 360 data installer, Android ARM64 code generator/compiler/linker, Xenos shader translator, DXC shader compiler, Vulkan renderer and an app-local Turnip loader. The application builds the player's game library from their own supported game files on Android.

**The APK has been built and statically checked. This fork has not been installed or played on an AYN Thor in this development environment.** Its gameplay, visual correctness, controller behavior, memory use, temperature and sustained frame rate remain device acceptance tests. A compiled APK and passing host tests do not establish those results.

## What to install

Install `Thor-GTAV-Native-0.5.0-thor2.apk` on the Android device. This is a separate application (`dev.thor.gtav`), so it can coexist with the original upstream application. It does not import that application's private files or saves automatically.

Android may ask you to allow your browser or file manager to install this APK. This is ordinary APK installation; the game app does not request root, ADB, developer options, device administration, accessibility control or permission to install other applications.

The build targets ARM64, Android 11 or later, and Vulkan 1.2. The intended device is the AYN Thor Base, whose manufacturer lists Snapdragon 8 Gen 2, 8 GB RAM, 128 GB storage and Android 13. Other devices and firmware revisions have not been verified here. The game uses a landscape Android surface; a separate dual-screen gameplay interface is not implemented.

The source archive is for development and inspection. You do not need to build it, install a terminal, prepare a game pack on a PC or download a shader pack to use the APK.

## Updating the previous Thor build

This APK uses the same package and signing certificate as the previous `0.5.0-thor1` APK. Install it over that application to retain its private installed data, saves, settings and source-document grants. Open **First setup / Resume / Verify files**, then choose **Install / Resume** to verify and rebuild for the updated native host. The source ISO files are needed only if installed data needs repair; the game's generated native library is rebuilt locally against the current runtime.

This revision corrects Vulkan swapchain buffer-limit handling, uses one on-device linker worker, commits the linker's input list atomically, and records native startup failures. It does not add measured Thor gameplay results. See `docs/THOR2_CHANGES.md` for the changes and exact validation scope.

## First setup

1. Open **Thor GTA V Native**. Before the launcher or any settings, it asks exactly:

   **“Do you legally own and have the right to use the GTA V game files you are about to import?”**

   Accepting records your declaration locally. It is not a license-verification service. Declining exits.

2. Choose **First setup / Resume / Verify files**. Keep your own Install disc ISO, Play disc ISO and original TU27 package available as local files. Compressed archives, cloud-only streams and other game editions are not supported inputs to this UI.

3. Choose the game-data destination if needed. Available locations are Android-provided app-owned directories on internal, primary external or available removable storage. The native runtime needs ordinary filesystem paths; arbitrary document-provider destination trees are not implemented. The compiled executable library and build tools always use internal private app storage.

4. Select the three sources using Android's document picker. The app requests access only to those documents. It asks for write access to the Install image where supported so that an optional, separately confirmed deletion can occur later. Play and TU27 are read-only inputs. The manifest contains no broad storage or media permission.

5. Choose **Install / Resume**. The installer checks the discs' actual contents and the title-update package, extracts required files and verifies their sizes and SHA-256 hashes against the bundled reference manifest. It rejects mismatched executables, updates, missing install-partition files and mismatched required assets. A legally owned copy from a different unsupported revision can still fail these exact compatibility checks.

6. The bundled ReXGlue code generator produces C++ from the installed game executable and TU27, verifies the generated output against the reference, compiles it with ARM64 Clang and links it with LLD into your private `libgtav_game.so`. This generated game library is not in the downloadable APK.

7. Return to the launcher and choose **Play**. The launcher verifies the completed build's receipts before starting the separate game process. Xbox shaders are discovered, translated through XenosRecomp and DXC, and cached locally as the game encounters them. First-use shader work can cause missing effects while compilation completes or visible hitches; a stable 30–60 fps first launch is not promised.

Budget for the original images, approximately 16 GB of installed data, and several GiB of private build space. The upstream release suggests approximately 40 GB during a complete image-based setup; allow extra room for this fork's retained recovery objects. Free-space checks can stop setup, but are not a guarantee against storage being consumed by other apps during the operation.

There are no downloads, account sign-ins or server activation steps in this workflow. The APK has no `INTERNET` permission. The data-copy/build foreground service and its notification keep you informed when the setup screen is closed. Notification permission is optional on supported Android releases; it is not network access.

## Interruptions and repair

The foreground service owns the work instead of the Activity. Rotating or recreating a screen does not create another compiler job. **Stop safely** cancels the current job and retains verified work. If Android kills the process, return to Setup and select Resume.

Resume re-hashes completed extracted files and compiled objects. Objects are accepted only with a complete receipt, a matching build/command/input identity and a valid ARM64 object file. A partial object, corrupt receipt, changed source, different compiler or different interface/header causes the affected work to be rebuilt. Incomplete code generation restarts that stage; a fully verified generated set can be reused.

The compilation policy caps Android compiler subprocesses at two. The final Android linker uses one worker to reduce parallel-linking pressure. Shader translation also uses two workers. Setup stops under reported severe thermal pressure or low available memory and can be resumed after conditions improve. These policies reduce concurrency; they do not establish a hard 5 GB allocation limit.

Use **Verify every installed file** for a complete size/SHA-256 pass. A failed or cancelled verification removes the installed-data marker so the launcher cannot treat that verification as successful. Re-select the original sources and Resume to repair missing or damaged files.

## Settings and presets

The launcher and the native overlay share `gtav_settings.ini`. These are actual renderer/game cvars, not a separate set of cosmetic values. Custom settings can be saved and loaded as named profiles in the launcher.

| Setting | High looks | Balanced | Performance — default |
|---|---:|---:|---:|
| Render scale, relative to the game's native target | 1.0 | 0.75 | 0.5 |
| Texture mip levels skipped | 0 | 0 | 1 |
| Anisotropic filtering ceiling | 8× | 4× | 2× |
| Texture-cache budget | 512 MiB | 384 MiB | 256 MiB |
| Geometry-cache budget | 96 MiB | 96 MiB | 64 MiB |
| Reflection-cube update cadence | Every frame | Every 2 frames | Every 2 frames |
| Requested FPS cap | 30 | 30 | 40 |
| Free-roam pedestrian multiplier | 1.0 | 0.65 | 0.35 |
| Free-roam traffic multiplier | 1.0 | 0.60 | 0.35 |

All three enable VSync, asynchronous pipeline compilation and the native per-pixel shadow correctness path. They retain a 30 fps vehicle-simulation setting because upstream documents altered vehicle handling above the Xbox rate. This can make a vehicle scene run below the profile's requested general cap. The 40 and 60 options are frame-rate limits, not evidence that those rates will be achieved.

Resolution scale takes effect on the next game launch. Texture filtering/LOD controls, cache budgets, reflection cadence, frame cap and ambient spawning multipliers are connected to native runtime behavior. Texture-cache budgets do not represent the game's total RAM, all Vulkan allocations or the Android system's memory usage.

Ambient density uses the verified TU27 script-native handlers once per observed guest frame. It changes spawning over time; it does not forcibly delete existing pedestrians or vehicles. It is suppressed during missions and active cutscenes, and another game script may still change the frame's density. Lower values are fractions of the game's normal ambient population, not exact counts.

### Features still unsupported

No controls are presented as functional for complete shadow removal, shadow quality/distance, complete reflection removal, grass quality/density, ambient occlusion, draw distance, geometric LOD, selectable anti-aliasing, pedestrian/traffic variety, distance-based entity removal or automatic resolution changes during gameplay. Reliable hooks and lifecycle handling for those requested features have not been completed. The partial point-light and grass-cull natives found during investigation were not treated as safe global replacements.

Dynamic resource protection changes frame and cache ceilings. It does not implement a general automatic graphics-quality system. Background work management applies to this application's workers; the app does not kill other applications or manage Android's system scheduler with privileged access.

## RB + B and genuine pause requests

Press **RB + B** together on one controller, then release both before trying the chord again. Duplicate button events or mixing buttons from different controllers do not toggle the overlay repeatedly.

The native implementation requests the game's normal START pause, waits for the known TU27 frontend pause state, and opens the overlay only after acknowledgement. Rendering stays active. Closing the overlay requests resume only when this overlay initiated the pause. A game pause you had already opened remains open.

If pause cannot be acknowledged or resume times out, the app reports that condition; it does not silently label running gameplay as paused. This uses the game's ordinary pause mechanism, whose simulation/audio behavior still needs verification on the actual game and hardware. A cutscene or other game state can refuse ordinary pausing.

The overlay also supports normal gamepad navigation and a touch-menu entry point. Controller mapping and exact pause/audio/timer behavior have not been physically tested on the Thor here.

## Memory, temperature and frame measurements

The game samples Android thermal status, available thermal headroom and its own process PSS. Headroom is requested no more frequently than every ten seconds; unsupported readings remain unavailable. It is a relative thermal-pressure measure, not degrees Celsius.

The resource governor temporarily caps actual frame rate and texture/geometry cache budgets under increasing pressure. Its ceilings are 40/30/24 fps, 384/256/128 MiB textures and 96/64/48 MiB geometry, always constrained by the user's lower requested values. Critical pressure is allowed to reduce the cap below 30. Recovery happens gradually after at least 30 seconds of lower pressure, and temporary settings do not overwrite the saved profile.

The native menu shows requested and effective values. Local `thor_resources.csv` records real samples and successful presentation-call counts at approximately five-second intervals. The mean interval is between successful host presentation returns; it is not GPU execution time, a per-frame trace, a guaranteed visible display refresh rate or a 1% low result. CSV files rotate at about 2 MiB each.

Process PSS is Android's proportional accounting for the game process. It excludes separately executing shader compiler processes and is not an exact total of all physical GPU, system and application memory. No measured FPS, PSS, temperature or extended-play result is bundled in this release.

The target of roughly 50–70°C cannot be enforced by an ordinary application across arbitrary sensor implementations. No CPU/GPU sensor is fabricated, battery temperature is not substituted for a CPU/GPU temperature, and no clock, fan or thermal-protection override is attempted.

## Local Turnip drivers

The system Vulkan driver is selected by default. Open **Local GPU drivers** with the game closed to import a trusted local Mesa Turnip ZIP. Nothing is fetched from the internet.

The importer checks archive paths, duplicates, size bounds, metadata and ARM64 library headers, copies the package into internal private storage, and saves hashes for later integrity checks. These checks do not authenticate the publisher or establish that arbitrary native code is trustworthy.

At launch the native loader uses libadrenotools and attempts a real Vulkan instance and graphics-device creation. It checks that a custom candidate actually reports Mesa Turnip on Qualcomm hardware and supports the required Vulkan/surface/swapchain facilities. Failed compatibility checks fall back to the system driver before the renderer starts. A startup marker that remains uncleared after an interrupted custom-driver startup selects the system driver on the next launch. This is a startup recovery mechanism, not a diagnosis of every later game crash.

The menu reports the selected package separately from the driver actually initialized. A fresh game process is required to change drivers. Shader/tool build identities invalidate obsolete local caches; Vulkan pipeline-cache headers are also checked against the actual GPU vendor, device and driver UUID, including a system-driver fallback.

Rootless custom-driver execution still requires device acceptance testing. Successfully inspecting a ZIP is not equivalent to successful gameplay with it.

## Safely removing the original Install image

The game loads installed files and its private compiled library. It does not keep the original disc descriptors open during gameplay.

The cleanup flow requires all of the following:

1. A completed verified install/build.
2. Native evidence of continuing valid player-script activity and successful presentations in a session.
3. Similar evidence from a separate cold launch of the same compiled library.
4. Your explicit confirmation that the story/save actually loaded and played correctly.
5. A fresh complete verification of installed required files.
6. A matching SHA-256 fingerprint for the originally selected Install image.
7. Your final confirmation identifying the exact image to delete.

Frame/script evidence cannot establish visual or gameplay correctness by itself, which is why the manual gameplay confirmation remains required. Cleanup never automatically removes the Play image, TU27, installed game files or saves. If the document provider does not grant deletion, retain the image or remove that specific redundant source in your file manager after verification.

## Diagnostics and outstanding acceptance tests

**Export local diagnostics** writes a bounded ZIP to a destination you choose through Android. It includes selected local text logs, settings, build metadata, driver status and thermal/PSS/presentation samples. This revision also includes Java launch errors, native bootstrap status/logs, and Android’s retained process-exit reasons for this application. A signal or exit code is reported as recorded; it is not automatically labelled an out-of-memory crash. No root access or ADB is needed to export these records. It does not send anything, include game assets or copy saves, executables or shader binaries.

The following remain unverified here: physical APK installation; real disc import; the full on-device generated-game build; shader translation on the Thor; successful story/save launch; visual and controller correctness; pause simulation/audio behavior; density changes during play; actual custom-driver execution; offline device behavior; source-free cold launch; sustained frame pacing, memory, thermal and stability results.

For an acceptance session, use local files with connectivity off, run full setup, play the same repeatable walking/driving scene with each profile, test RB+B while moving and during ordinary game pause, verify audio/timer behavior, close and cold-launch the same save, then export diagnostics. Test custom drivers separately so results can be attributed to the active driver. Do not approve source cleanup until the cold story load has actually succeeded.

## Source and attribution

This fork is GPL-3.0-or-later. The source archive includes the patched native project, Android app, build scripts, native regression tests, the matching dependency source trees and licensing/relinking notices. The APK packages the exact authenticated upstream ARM64 compiler/SDK components and freshly rebuilt fork runtime/installer/entry/driver components. No game data or generated game library is included.

Developer instructions: `tools/thor/README.md`. Native integration and precise implementation limits: `docs/THOR_NATIVE_IMPLEMENTATION.md`. Build provenance and host-test evidence accompany the binary. The developer's APK-build toolchain is separate from the end user's entirely Android-based game setup.

Primary references:

- Upstream release and checksums: https://github.com/andrewnakas/gtav-recomp/releases/tag/v0.5.0-android
- AYN model specifications: https://www.ayntec.com/products/ayn-thor
- Android document access: https://developer.android.com/training/data-storage/shared/documents-files
- Android thermal API: https://developer.android.com/games/optimize/adpf/thermal
- libadrenotools: https://github.com/bylaws/libadrenotools

The upstream author reports reaching the open world on a Galaxy S23 FE with the upstream release. That is useful upstream evidence and is not a gameplay test of this fork or of the AYN Thor.
