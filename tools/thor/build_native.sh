#!/usr/bin/env bash
# Source-build the native game host/renderer and installer. Proprietary game
# code is neither input nor output: it is generated later on the user's phone.
# Tools and authenticated upstream release assets must already be local.
set -euo pipefail
root_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
ndk_dir="${ANDROID_NDK_HOME:?Set ANDROID_NDK_HOME to Android NDK r29}"
upstream_apk="${THOR_UPSTREAM_APK:?Set THOR_UPSTREAM_APK to the original v0.5.0-android GTAV.apk}"
build_dir="${THOR_NATIVE_BUILD:-$root_dir/build/thor}"
cmake_cmd="${THOR_CMAKE:-cmake}"
ninja_cmd="${THOR_NINJA:-ninja}"
jobs="${THOR_BUILD_JOBS:-3}"
[[ "$jobs" =~ ^[1-9][0-9]*$ ]] || { printf '%s\n' 'THOR_BUILD_JOBS must be a positive integer.' >&2; exit 2; }
[[ -f "$ndk_dir/source.properties" ]] || { printf '%s\n' 'NDK source.properties not found.' >&2; exit 2; }
python3 - "$ndk_dir/source.properties" <<'PY'
import pathlib, re, sys
s = pathlib.Path(sys.argv[1]).read_text()
if not re.search(r'Pkg.Revision\s*=\s*29\.0\.14206865\s*$', s, re.M):
    raise SystemExit('This build is pinned to NDK r29, revision 29.0.14206865.')
PY
mkdir -p "$build_dir"
python3 "$root_dir/tools/thor/prepare_sdk_imports.py" --root "$root_dir" --apk "$upstream_apk" --out "$build_dir"
prefix="$build_dir/sdk-import"
# Only the renderer's original HLSL shaders are built on this development host.
# Xbox game shaders are discovered and translated later on the Android device.
# The Adreno int64-lowering script needs host SPIR-V assembler/disassembler tools.
"$cmake_cmd" -S "$root_dir/rexglue-sdk/thirdparty/spirv-tools" -B "$build_dir/host-spirv" -G Ninja \
  -DCMAKE_MAKE_PROGRAM="$ninja_cmd" -DCMAKE_BUILD_TYPE=Release \
  -DSPIRV-Headers_SOURCE_DIR="$root_dir/rexglue-sdk/thirdparty/spirv-headers" \
  -DSPIRV_SKIP_TESTS=ON -DSPIRV_SKIP_EXECUTABLES=OFF -DSPIRV_WERROR=OFF \
  -DSPIRV_TOOLS_BUILD_STATIC=ON
"$cmake_cmd" --build "$build_dir/host-spirv" --parallel "$jobs" --target spirv-as spirv-dis
export PATH="$build_dir/host-spirv/tools:$PATH"
"$cmake_cmd" -S "$root_dir/gtav" -B "$build_dir/native" -G Ninja \
  -DCMAKE_MAKE_PROGRAM="$ninja_cmd" \
  -DCMAKE_TOOLCHAIN_FILE="$ndk_dir/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-30 -DANDROID_STL=c++_shared \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DGTAV_GAME_DLL=ON -DCMAKE_FIND_ROOT_PATH="$prefix" \
  -Drexglue_DIR="$prefix/lib/cmake/rexglue" -DSDL3_DIR="$prefix/lib/cmake/SDL3" \
  -DCMAKE_FIND_PACKAGE_NO_PACKAGE_REGISTRY=ON \
  -DCMAKE_SHARED_LINKER_FLAGS="-Wl,-z,max-page-size=16384"
"$cmake_cmd" --build "$build_dir/native" --parallel "$jobs" \
  --target gtav gtav_setup gtav_main_shim gtav_driver main_hook hook_impl file_redirect_hook gsl_alloc_hook
python3 "$root_dir/tools/thor/record_native_build.py" --build "$build_dir"
printf 'Native host, installer and launcher built under %s\n' "$build_dir/native"
