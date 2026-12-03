#!/usr/bin/env bash
# Optional developer route: rebuild the supplied SDK/FFmpeg, retaining this fork's UI.
# No original maintainer home-directory configuration or network fetch is required.
set -euo pipefail
thor_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
thor_ndk="${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to Android NDK r29}"
thor_cmake="${THOR_CMAKE:-cmake}"
thor_ninja="${THOR_NINJA:-ninja}"
thor_jobs="${THOR_BUILD_JOBS:-3}"
thor_sdk_build="${THOR_SDK_BUILD:-$thor_root/build/thor-sdk}"
thor_sdk_prefix="${THOR_SDK_PREFIX:-$thor_root/build/thor-sdk-install}"
thor_stage="${1:-all}"
case "$thor_stage" in configure|build|install|all) ;; *) printf '%s\n' 'Use configure, build, install or all.' >&2; exit 2 ;; esac
[[ "$thor_jobs" =~ ^[1-9][0-9]*$ ]] || { printf '%s\n' 'THOR_BUILD_JOBS must be a positive integer.' >&2; exit 2; }
if [[ "$thor_stage" == configure || "$thor_stage" == all ]]; then
  "$thor_cmake" -S "$thor_root/rexglue-sdk" -B "$thor_sdk_build" -G Ninja \
    -DCMAKE_MAKE_PROGRAM="$thor_ninja" \
    -DCMAKE_TOOLCHAIN_FILE="$thor_ndk/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-30 -DANDROID_STL=c++_shared \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=23 \
    -DCMAKE_C_FLAGS="-march=armv8.2-a+lse+rcpc+dotprod" \
    -DCMAKE_CXX_FLAGS="-march=armv8.2-a+lse+rcpc+dotprod -fno-semantic-interposition" \
    -DCMAKE_SHARED_LINKER_FLAGS="-Wl,-Bsymbolic-functions,-z,max-page-size=16384" \
    -DCMAKE_INSTALL_PREFIX="$thor_sdk_prefix" \
    -DCMAKE_EXPORT_NO_PACKAGE_REGISTRY=ON -DCMAKE_FIND_PACKAGE_NO_PACKAGE_REGISTRY=ON \
    -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DREXGLUE_ENABLE_TRACY=OFF -DREXGLUE_BUILD_TESTS=OFF \
    -DSDL_X11=OFF -DSDL_WAYLAND=OFF
fi
if [[ "$thor_stage" == build || "$thor_stage" == all ]]; then
  "$thor_cmake" --build "$thor_sdk_build" --parallel "$thor_jobs"
fi
if [[ "$thor_stage" == install || "$thor_stage" == all ]]; then
  "$thor_cmake" --install "$thor_sdk_build"
  printf 'Rebuilt SDK installed in %s\nSet THOR_REBUILT_SDK_DIR to its directory containing librexruntime.so and librexgpu-xenos.so.\nThen rerun tools/thor/build_native.sh and tools/thor/package_apk.py.\n' "$thor_sdk_prefix"
fi
