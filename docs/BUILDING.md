# Building from source

The phone runs the local game preparation and recompilation. These are **developer** instructions for building or modifying the Android application on a Linux workstation. See `tools/thor/README.md` for detailed toolchain versions and the SDK relinking procedure.

## Toolchain

Install Android SDK platform 35/build-tools 35, Android NDK r29, CMake 3.25+, Ninja, JDK, Python 3 and a host C++ compiler. Do not add signing credentials to the repository.

Download the original `GTAV.apk` from the upstream `v0.5.0-android` release to `build_inputs/GTAV-upstream-0.5.0.apk`. It must have SHA-256:

`0856e2fc8cfebc610b1af0ed52d3f3f9fe7ce3180ee8184de58cb6b7adfbe615`

```sh
export ANDROID_NDK_HOME=/absolute/path/to/android-ndk-r29
export ANDROID_SDK_ROOT=/absolute/path/to/android-sdk
export THOR_UPSTREAM_APK="$PWD/build_inputs/GTAV-upstream-0.5.0.apk"
export THOR_BUILD_JOBS=3
tools/thor/build_native.sh

export THOR_SIGNING_KEYSTORE=/absolute/private/path/to/release.jks
export THOR_SIGNING_ALIAS=your-key-alias
read -rsp 'Keystore password: ' THOR_KEYSTORE_PASSWORD
export THOR_KEYSTORE_PASSWORD
python3 tools/thor/package_apk.py
unset THOR_KEYSTORE_PASSWORD THOR_KEY_PASSWORD
```

This builds the Android app and native host. The supplied scripts reuse authenticated upstream compiler/shader-tool binaries by default. Rebuilding compiler binaries themselves uses `tools/android/build_llvm.sh` and `tools/android/build_dxc.sh`. Rebuilding SDK source is described in `tools/thor/README.md`.

To publish a modified binary, include the complete corresponding GPL/LGPL source and third-party licences. Developer machine setup and application compilation are distinct from the on-device compilation of the player's game.
