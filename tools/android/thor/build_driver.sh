#!/usr/bin/env bash
# Build only the source-owned driver loader and hooks, never a downloaded GPU driver.
set -euo pipefail
THOR_ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../../.." && pwd)"
: "${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to an installed Android NDK}"
THOR_CMAKE="${CMAKE:-cmake}"
THOR_DRIVER_OUT="${THOR_DRIVER_OUT:-$THOR_ROOT/build/thor-driver}"
mkdir -p "$THOR_DRIVER_OUT/source"
cp "$THOR_ROOT/tools/android/thor/driver-CMakeLists.txt" "$THOR_DRIVER_OUT/source/CMakeLists.txt"
"$THOR_CMAKE" -S "$THOR_DRIVER_OUT/source" -B "$THOR_DRIVER_OUT" -G Ninja \
  -DTHOR_PROJECT_ROOT="$THOR_ROOT" \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-30 -DANDROID_STL=c++_shared \
  -DCMAKE_BUILD_TYPE=Release
"$THOR_CMAKE" --build "$THOR_DRIVER_OUT" --parallel "${THOR_BUILD_JOBS:-2}" \
  --target gtav_driver main_hook hook_impl file_redirect_hook gsl_alloc_hook
mkdir -p "$THOR_DRIVER_OUT/package"
cp "$THOR_DRIVER_OUT/libgtav_driver.so" "$THOR_DRIVER_OUT/package/"
for THOR_LIB in main_hook hook_impl file_redirect_hook gsl_alloc_hook; do
  cp "$THOR_DRIVER_OUT/adrenotools/src/hook/lib$THOR_LIB.so" "$THOR_DRIVER_OUT/package/"
done
printf 'Driver module and four hooks: %s\n' "$THOR_DRIVER_OUT/package"
