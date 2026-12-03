#!/usr/bin/env python3
"""Import the exact v0.5.0 Android SDK binaries for a source-built native fork.

This does not produce, extract or download any game code. The matching complete
source tree must already be present; the release APK is authenticated by its
published SHA-256 before its open-source tools/runtime libraries are reused.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import zipfile

UPSTREAM_APK_SHA256 = "0856e2fc8cfebc610b1af0ed52d3f3f9fe7ce3180ee8184de58cb6b7adfbe615"
LIBRARIES = (
    "libc++_shared.so", "libclang_exe.so", "libdxc_exe.so", "libdxcompiler.so",
    "libgtav_fast.so", "libgtav_setup.so", "liblld_exe.so", "libmain.so",
    "librexglue_exe.so", "librexgpu-xenos.so", "librexruntime.so", "libxenosrecomp_exe.so",
)
SDK_RELINK_LIBRARIES = ("librexruntime.so", "librexgpu-xenos.so")
SDK_RELINK_OPTIONAL = ("librexglue_exe.so",)


def arm64_elf(data, name):
    if len(data) < 64 or data[:6] != b"\x7fELF\x02\x01" or int.from_bytes(data[18:20], "little") != 183:
        raise SystemExit(f"Binary is not little-endian ARM64 ELF: {name}")


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def write_changed(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    content = content.encode() if isinstance(content, str) else content
    if not path.exists() or path.read_bytes() != content:
        path.write_bytes(content)


def quoted(path):
    return '"' + str(path).replace("\\", "/").replace('"', '\\"') + '"'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--apk", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--rebuilt-sdk-dir", type=Path, default=os.environ.get("THOR_REBUILT_SDK_DIR"),
                        help="Explicit locally rebuilt compatible SDK runtime directory, for example to relink FFmpeg.")
    args = parser.parse_args()
    root, apk, out = args.root.resolve(), args.apk.resolve(), args.out.resolve()
    if digest(apk) != UPSTREAM_APK_SHA256:
        raise SystemExit("The upstream APK does not match the published v0.5.0-android SHA-256.")
    sdk = root / "rexglue-sdk"
    for required in [sdk / "include/rex/runtime.h", sdk / "cmake/rexglue_helpers.cmake",
                     sdk / "thirdparty/sdl3/include/SDL3/SDL.h"]:
        if not required.is_file():
            raise SystemExit(f"Missing complete corresponding source: {required}")
    prefix = out / "sdk-import"
    libraries = prefix / "lib"
    libraries.mkdir(parents=True, exist_ok=True)
    original_hashes = {}
    with zipfile.ZipFile(apk) as archive:
        for name in LIBRARIES:
            data = archive.read("lib/arm64-v8a/" + name)
            arm64_elf(data, name)
            original_hashes[name] = hashlib.sha256(data).hexdigest()
            if args.rebuilt_sdk_dir and (name in SDK_RELINK_LIBRARIES or
                    (name in SDK_RELINK_OPTIONAL and (args.rebuilt_sdk_dir / name).is_file())):
                path = args.rebuilt_sdk_dir / name
                if not path.is_file():
                    raise SystemExit(f"Explicit rebuilt SDK directory must contain: {path}")
                data = path.read_bytes()
                arm64_elf(data, path)
            write_changed(libraries / name, data)
        write_changed(out / "upstream-kit.zip", archive.read("assets/kit.zip"))

    # The release's runtime exports SDL3/fmt/spdlog itself. Linking additional
    # copies would split global registries, so expose the matching headers only.
    include_paths = [prefix / "include", sdk / "include"]
    include_paths.extend(sdk / "thirdparty" / part for part in (
        "simde", "simde/simde", "fmt/include", "spdlog/include", "tomlplusplus/include",
        "sdl3/include", "utfcpp/source", "imgui", "disruptorplus/include", "renderdoc",
        "xxHash", "o1heap/o1heap", "vulkan-headers/include", "vulkan-memory-allocator/include",
        "spirv-tools/include",
    ))
    for path in include_paths[1:]:
        if not path.is_dir():
            raise SystemExit(f"Missing SDK header directory: {path}")
    version = (sdk / "include/rex/version.h.in").read_text()
    for key, value in {
        "REXGLUE_DERIVED_MAJOR": "0", "REXGLUE_DERIVED_MINOR": "10",
        "REXGLUE_DERIVED_PATCH": "0", "REXGLUE_DERIVED_TWEAK": "0",
        "REXGLUE_FULL_VERSION": "0.10.0", "REXGLUE_NUMERIC_VERSION": "0.10.0",
        "REXGLUE_FLOOR_VERSION": "0.10", "REXGLUE_VERSION_CHANNEL": "release",
        "REX_PLATFORM": "android-arm64", "REXGLUE_BUILD_TIMESTAMP": "upstream-v0.5.0-android",
    }.items():
        version = version.replace("@" + key + "@", value)
    write_changed(prefix / "include/rex/version.h", version)

    cmake = [
        "# Build-local SDK import; origin and hashes are recorded in upstream-binaries.json.",
        "include_guard(GLOBAL)",
        'set(REXGLUE_VERSION_STRING "0.10.0")',
        "set(REXGLUE_USE_VULKAN ON)",
        "set(REXGLUE_SHARE_DIR " + quoted(sdk / "src/ui") + ")",
        "include(" + quoted(sdk / "cmake/rexglue_helpers.cmake") + ")",
        "add_library(rex::runtime SHARED IMPORTED GLOBAL)",
        "set_target_properties(rex::runtime PROPERTIES",
        "  IMPORTED_LOCATION " + quoted(libraries / "librexruntime.so"),
        "  IMPORTED_SONAME librexruntime.so",
        "  INTERFACE_INCLUDE_DIRECTORIES " + quoted(";".join(map(str, include_paths))),
        '  INTERFACE_COMPILE_DEFINITIONS "REX_HAS_VULKAN=1;SPDLOG_FMT_EXTERNAL;SPDLOG_COMPILED_LIB")',
        "add_library(rex::system ALIAS rex::runtime)",
        "add_library(rex::kernel ALIAS rex::runtime)",
        "set(rexglue_FOUND TRUE)",
    ]
    write_changed(prefix / "lib/cmake/rexglue/rexglueConfig.cmake", "\n".join(cmake) + "\n")
    write_changed(prefix / "lib/cmake/rexglue/rexglueConfigVersion.cmake", """
set(PACKAGE_VERSION "0.10.0")
if(PACKAGE_FIND_VERSION VERSION_GREATER PACKAGE_VERSION)
  set(PACKAGE_VERSION_COMPATIBLE FALSE)
else()
  set(PACKAGE_VERSION_COMPATIBLE TRUE)
  if(PACKAGE_FIND_VERSION VERSION_EQUAL PACKAGE_VERSION)
    set(PACKAGE_VERSION_EXACT TRUE)
  endif()
endif()
""".lstrip())
    write_changed(prefix / "lib/cmake/SDL3/SDL3Config.cmake", "\n".join([
        "if(NOT TARGET SDL3::Headers)",
        "  add_library(SDL3::Headers INTERFACE IMPORTED GLOBAL)",
        "  set_target_properties(SDL3::Headers PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "
        + quoted(sdk / "thirdparty/sdl3/include") + ")",
        "endif()", "set(SDL3_FOUND TRUE)", "set(SDL3_Headers_FOUND TRUE)", "",
    ]))
    relinked = {name: digest(libraries / name) for name in SDK_RELINK_LIBRARIES + SDK_RELINK_OPTIONAL
                if args.rebuilt_sdk_dir and (args.rebuilt_sdk_dir / name).is_file()}
    write_changed(out / "upstream-binaries.json", json.dumps({
        "upstream_release": "v0.5.0-android", "apk_sha256": UPSTREAM_APK_SHA256,
        "original_native_libraries": original_hashes,
        "native_libraries": {name: digest(libraries / name) for name in LIBRARIES},
        "runtime_is_reused": not bool(relinked),
        "runtime_matching_source": "ReXGlue v0.10.0 f5337cd plus release patches and any explicitly supplied local modifications",
        "rebuilt_sdk": {"directory": str(args.rebuilt_sdk_dir.resolve()), "libraries": relinked}
                       if relinked else None,
    }, indent=2) + "\n")
    print(prefix)


if __name__ == "__main__":
    main()
