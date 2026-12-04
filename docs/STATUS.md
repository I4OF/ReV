# Status

Release baseline: `0.5.0-thor3` (experimental).

## Verified in the saved build reports

- APK packaging, native compilation and APK signature checks.
- Host-rendered launcher and native settings UI tests.
- Storage cleanup safety assertions and installer recovery regression tests.
- Synthetic ARM64 compiler/linker execution tests from the preceding fork.

## Not verified on the AYN Thor

- Full installation using the user's retail discs and TU27.
- Gameplay and repeatable cold launch.
- RB+B pause behaviour during live game simulation.
- 30–60 FPS, game-memory use below 5 GB, or device temperatures.
- Real Turnip compatibility and stability under sustained gameplay.

## Not implemented as native settings

Global shadow removal/quality/distance, complete reflection removal, grass removal/density, ambient occlusion, draw distance/LOD, selectable anti-aliasing, and adaptive resolution. The application retains only native controls present in the source.

Do not describe the APK as tested playable on Thor until those checks have been completed on hardware.
