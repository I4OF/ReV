# GTA V Offline for Android

**I4OF — Itching-4-Offline-Fun**

An experimental Android fork of [andrewnakas/gtav-recomp](https://github.com/andrewnakas/gtav-recomp) focused on offline setup and native compilation on Snapdragon hardware. The target is the AYN Thor Base (Snapdragon 8 Gen 2, 8 GB RAM), using a personally obtained Xbox 360 GTA V Install Disc, Play Disc and Title Update 27. No game data is supplied.

**Status: experimental.** The APK and development tests have been built, but successful GTA V gameplay, cold boot, controller pause, FPS, memory and thermals have not been verified on the AYN Thor. Do not mistake the included menu screenshots for gameplay tests.

## Download

Use **[Releases](../../releases/latest)** for the Android APK. Under **Assets**, download `Thor-GTAV-Native-0.5.0-thor3.apk`. The release page is the primary download; the direct asset link and a GitHub CLI method are in [Downloading](docs/DOWNLOADING.md). This repository does not use a separate file-hosting mirror.

## Requirements

- Android 11+ ARM64 phone or handheld with a Vulkan-capable GPU.
- Xbox 360 GTA V Install Disc and Play Disc files from a copy you have the right to use.
- Title Update 27 (`tu00000009_00000000`).
- Approximately 40 GB available during initial setup is a prudent starting allowance; the actual requirement depends on installed and intermediate files.
- A controller is recommended.

The APK runs without Internet access, root, developer options or unrestricted storage permission. Files are selected through Android's system picker. It asks the owner-declaration question before setup.

## Install and play

1. Install the signed APK from Releases on your Android device.
2. Confirm your right to use the selected game files.
3. Select the Install ISO, Play ISO and TU27, and an offered app-owned game directory.
4. Run **Install / Resume**. The app validates and extracts the media and builds the runtime library locally.
5. Once the installation checks pass, select **Play**. Start with the system driver and **Performance** profile.
6. If startup fails, export local diagnostics from the launcher and file an issue without attaching game files, logs containing game memory or translated shaders.

Compiling successfully does **not** guarantee the game will run on your hardware. [Known limitations](docs/STATUS.md) lists what has and has not been verified.

## Interface

![Launcher](docs/screenshots/launcher.png)

![Native settings](docs/screenshots/in-game-settings.png)

These are desktop-rendered previews of the app's UI. Graphics controls remain the fork's existing settings, not settings copied from the visual references.

## Storage and disc cleanup

The installed game uses extracted files, not the original ISO files, once installation succeeds. Only remove your original ISOs after full file verification, a successful story load, and a separate cold launch. The built-in guarded deletion action covers the **Install ISO only**; remove the original **Play ISO** manually if you choose. Do **not** remove installed `data/game`, `data/update`, `data/user`, or the compiled game library.

**Storage and cleanup** shows measured locations and sizes, and has actions for shader caches and leftover setup objects. Clearing shader caches makes the game compile shaders again. [Storage details](docs/STORAGE.md).

## Source and builds

This repository includes the Android app, native host, installer, renderer integration, build scripts, tests, and the corresponding third-party source trees used by this fork. To build your own APK, follow [Building](docs/BUILDING.md). Developers need the Android SDK/NDK and the authentic upstream shell APK; **players do not need a PC** for the intended on-device install workflow.

Releases should contain the APK and complete corresponding source archive. The APK is too large for normal Git history, so it belongs in GitHub Release assets, not a tracked repository file. [Release checklist](docs/RELEASING.md).

## Credits and licence

Maintained by **I4OF (Itching-4-Offline-Fun)**. Based on [andrewnakas/gtav-recomp](https://github.com/andrewnakas/gtav-recomp) with ReXGlue, XenosRecomp, Plume, SDL and other components listed in the source and `LICENSES/` notices embedded in the APK. The project code is licensed under **GPL-3.0-or-later**. Third-party components retain their own terms. Original copyright notices and corresponding-source obligations apply to redistributions.

The launcher icon and background are original generated artwork; the source files and notice are in `tools/android/artwork/`. They are not Rockstar assets.

Grand Theft Auto V is a trademark of Take-Two Interactive Software. This project is not affiliated with Rockstar Games, Take-Two Interactive, Microsoft, Google or AYN. Do not upload discs, updates, game executables, recompiled game libraries, translated game shaders, saves or game data.
