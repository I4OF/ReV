# Thor native: storage and cleanup

Applies to `0.5.0-thor3` / Android package `dev.thor.gtav`. This guide follows the included source code. It does not claim successful GTA V gameplay or measured performance on an AYN Thor.

## Where to go

Open **Storage and cleanup** on the launcher. The screen shows the actual selected game folder, the private library/setup folder, free space and measured category sizes. Scanning runs in the background and skips symbolic links. Sizes count regular-file bytes; allocated disk space can differ.

| Action | Route in thor3 | What it does |
| --- | --- | --- |
| Rebuild shader caches | Storage and cleanup → **Shader cache maintenance** | Clears only the selected game's `shader_cache` and `spirv` folders after confirmation. |
| Remove leftover setup work | Storage and cleanup → **Clear leftover setup build files** | Verifies the current compiled library and its receipt, then clears only the private `build` folder. |
| Review Install ISO deletion | Storage and cleanup → **Verify data and review Install-image cleanup** | Uses the existing Setup verification, cold-launch evidence, source fingerprint and final deletion confirmation. |
| Verify installed data | **First setup / Resume / Verify files** → **Verify every installed file** | Re-hashes the installed files against the supported release manifest. |

The earlier launcher shortcuts **Shader cache maintenance** and **Verify data and review Install-image cleanup** remain available. Their scopes and existing verification gates are retained. Close the game and stop Setup before cleanup. Leaving the storage screen can stop its maintenance worker; remaining cache files can be cleared later.

## Exact folders

`<game-folder>` and `<private-files>` below are the two paths displayed by the storage screen. The game folder is the app-owned destination selected in Setup. Typical locations are `/storage/emulated/0/Android/data/dev.thor.gtav/files`, an app-specific SD-card folder, or `<private-files>/game-home`. Private files normally reside at `/data/user/0/dev.thor.gtav/files`; Android can expose an equivalent alias. Use the app's displayed paths rather than assuming a particular volume.

| Path | Contents | Keep or clear? |
| --- | --- | --- |
| `<game-folder>/data/game` | Extracted Play-disc files, including `default.xex`, and installed `default.xexp` from TU27 | **Keep.** Required game data and recompilation inputs. |
| `<game-folder>/data/update` | Installed TU27 `update.rpf` | **Keep.** Required update data. |
| `<game-folder>/data/user` | Extracted Install-disc content and user/save data | **Keep the entire folder.** |
| `<game-folder>/data/data_installed.txt` | Verified installation marker | **Keep.** Do not remove markers as “temporary files.” |
| `<game-folder>/spirv` | Locally translated shaders and related cache files | Rebuildable through **Shader cache maintenance**. |
| `<game-folder>/shader_cache` | Shader translation work and pipeline caches, including `pipelines.bin` and `vk_pipelines.bin` | Rebuildable through **Shader cache maintenance**. |
| `<game-folder>/tools/shader_common.h` | Support header used by the bundled shader translator | **Keep.** It is required support, not a disposable shader cache. |
| `<game-folder>/gtav_settings.ini`, `controls.ini` | Local configuration | **Keep.** |
| `<private-files>/libgtav_game.so` and `game.receipt` | Locally compiled game and its verification receipt | **Keep.** Required for launching. |
| `<private-files>/kit` | Bundled offline build kit and reference manifest | **Keep.** Setup and launch verification use it. |
| `<private-files>/build` | Generated code, reusable object files and build journal | Clear only with the guarded storage action after a complete verified build. |
| `<private-files>/gpu_drivers` | Imported local GPU-driver files and status | **Keep** while using those drivers. |

Setup already attempts to remove `<private-files>/build` after successfully writing the compiled library's receipt. The new cleanup action is for leftovers. Interrupted setup intentionally retains verified work; clearing it can make the next rebuild slower. There is no blanket “delete unnecessary files” operation and no cleanup of installed data, saves, the library, kit or receipts.

Shader caches rebuild on the Android device. Clearing them can increase first-use compilation stalls and loading time; it is useful for troubleshooting or reclaiming their current space, rather than a routine FPS improvement.

## Can the Install and Play ISOs be deleted?

**Both original ISOs stop being runtime inputs after extraction.** The native game opens the extracted data roots and the private compiled library, not either original ISO. Before removing a source:

1. Finish Setup and verify every installed file.
2. Launch the game, load a story/save and check that it is playable.
3. Quit the game, launch it in a fresh process and check the story/save again.
4. Use the launcher's **Confirm successful story load after cold launch** only after observing that result. Automatic script/presentation evidence alone does not prove visual correctness.

The app offers deletion of the **selected original Install ISO only**. Its existing flow rechecks all installed files, the compiled library and the original source fingerprint; it then asks for confirmation before deleting that document. It also requires the document provider's write/delete support.

The **Play source is read-only in this app**. There is no Play-ISO delete command or new write permission for it. If you choose to delete that original after the same checks, use your Android file manager and identify the actual source you selected. Original source files remain at their selected locations; their individual sizes are not measured by this screen.

Keep an independent backup of your lawful discs and TU27 for recovery. Missing or damaged installed data, a fresh installation, or lost app storage can require those sources again. Deleting the original image removes that local backup; it does not remove the already extracted files.

## Updating to this APK

Install thor3 **over the existing compatible Thor APK as an update**. With the same application identity and signing key, the update retains the selected app-owned folders and existing app state. Do not uninstall the existing app to work around an update/signature conflict if you need its install and saves.

This APK has a new version/update stamp and runtime. Its old compiled-library receipt is deliberately rejected. Open **First setup / Resume / Verify files → Install / Resume** to rebuild against this APK. This rebuild can proceed without the original ISOs when the installation marker and extracted data remain intact: `InstallJob` skips source import for an existing install, and the native builder hashes and stages installed `data/game/default.xex` and `default.xexp` for code generation. This is a verified source-code path, not a device-test result. Missing/corrupt inputs or an absent installation marker require recovery before proceeding.

A successful rebuild resets the previous launch evidence and story confirmation. Repeat the two-launch checks and story-load confirmation for the rebuilt version before source cleanup. Changed shader/compiler/runtime identities can also invalidate old shader caches, so first-use hitches may return after the update.

## Android's storage buttons

Android **Clear cache** targets the app's designated cache areas. This app's `shader_cache` and `spirv` directories are inside its persistent game folder, so use **Shader cache maintenance** to clear those specific folders. The Android platform distinguishes persistent files from its internal and external cache directories. [Android app-specific storage documentation](https://developer.android.com/training/data-storage/app-specific)

**Clear storage / Clear data** removes the app's private data, its app-specific external data and its URI grants. Uninstalling also removes app-specific files. These operations can erase the installed game and saves; they are unsuitable for retaining this installation while removing shaders. [Android clearApplicationUserData documentation](https://developer.android.com/reference/android/app/ActivityManager#clearApplicationUserData()) · [Android app-specific storage lifecycle](https://developer.android.com/training/data-storage/app-specific)

## Source and validation notes

The path and rebuild audit follows `StoragePaths`, `GameActivity.getArguments`, `InstallJob.run` / `libraryProblem`, `RuntimeEvidence.reset`, native `Installer::RunAndroidOnDevice` / `Codegen`, `android_main_shim.cpp`, `native/paths.h`, `shader_compiler.cpp`, and the renderer's pipeline-cache paths. New cleanup code is confined to `StorageActivity` and `StorageMaintenance`; existing source-deletion gates are unchanged.

Run `sh tests/run_storage_maintenance_test.sh` from the source root. Its real temporary-file/symlink tests cover exact deletion scopes, preservation of installed data and saves, link roots/ancestors/cycles, unsafe path rejection, read-only usage measurement and interrupted cleanup. These are filesystem checks, not Android UI, gameplay, FPS, memory or temperature benchmarks. AYN Thor performance remains unverified.
