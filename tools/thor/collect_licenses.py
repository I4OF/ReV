#!/usr/bin/env python3
"""Preserve dependency licence texts in the APK; consumes only local sources."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil

SDK_COMPONENTS = [
    "FFmpeg", "aes_128", "cli11", "crypto/des", "disasm", "disruptorplus",
    "dxbc", "dxc", "fmt", "glslang", "imgui", "inja", "libmspack", "o1heap",
    "pe", "renderdoc", "sdl3", "simde", "spdlog", "spirv-headers", "spirv-tools",
    "stb", "tiny-aes-c", "tomlplusplus", "tracy", "utfcpp", "vulkan-headers",
    "vulkan-loader", "vulkan-memory-allocator", "xxHash",
]
XR_COMPONENTS = ["fmt", "smol-v", "xxHash", "zstd"]
PLUME_COMPONENTS = ["Vulkan-Headers", "VulkanMemoryAllocator", "volk"]
INLINE_COMPONENTS = ["disasm", "disruptorplus", "dxbc", "dxc", "pe", "renderdoc", "stb", "tiny-aes-c"]
LICENSE_NAME = re.compile(r"^(?:LICEN[CS]E|COPYING|NOTICES?|UNLICENSE)(?:$|[._-])", re.I)
COMMENT = re.compile(r"/\*[\s\S]*?\*/|(?:^[ \t]*//[^\n]*(?:\n|$))+", re.M)
NOTICE_WORDS = re.compile(r"copyright|permission is hereby granted|GNU.*License|public domain|"
                          r"unlicense|distributed under|SPDX-License", re.I)

FFMPEG_NOTICE = """FFmpeg in the Android Thor native fork

FFmpeg (https://ffmpeg.org) is used under LGPL-2.1-or-later. Original licence
texts are retained under sdk/FFmpeg/, including COPYING.LGPLv2.1. The upstream
Android SDK statically links its selected FFmpeg codecs into librexruntime.so;
the game host dynamically links librexruntime.so. The SDK's configuration does
not enable FFmpeg GPL or non-free codec components. Licence files for disabled
components are retained unchanged as part of the complete source distribution.

The corresponding patched ReXGlue SDK and its exact FFmpeg source accompany
this APK's source archive. To replace FFmpeg, modify that source and rebuild
the ARM64 Android SDK with tools/thor/rebuild_sdk.sh; the SDK's Android
FFmpeg overlay is supplied in this fork. The original upstream
tools/android/build_sdk.sh remains as a reference. Set THOR_REBUILT_SDK_DIR to the rebuilt
directory containing librexruntime.so and librexgpu-xenos.so; optionally include
a rebuilt librexglue_exe.so. Run tools/thor/build_native.sh and then
tools/thor/package_apk.py with the same setting to retain this fork's UI and
features. The scripts authenticate the remaining original toolchain binaries,
validate the replacement ARM64 libraries, rebuild the host, bind its outputs to
the SDK hashes, and check complete dependency and strong-symbol closure before
packaging. The replacement provenance is recorded in the build JSON.
Sign your replacement APK with your own key. Do not substitute a replacement
runtime from an unrelated SDK version. See SOURCE-THOR.txt, docs/ANDROID_STATUS.md
and tools/thor/README.md for the source layout and build inputs.

The application's source is provided, so the relinking route does not depend
on obtaining a private signing key or proprietary application object files.
Installing an APK signed with a different key requires a separate installation
or removing the previous package; keep your user game data backed up first.
No game data or recompiled game library is included in this distribution.
"""


def collect(root, ndk, output):
    if output.exists():
        shutil.rmtree(output)
    output.mkdir(parents=True)
    records = []

    def write(relative, data, source):
        if not data or b"\x00" in data:
            raise RuntimeError(f"Invalid licence text: {source}")
        data.decode("utf-8-sig")
        destination = output / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(data)
        records.append({"file": relative, "source": source,
                        "sha256": hashlib.sha256(data).hexdigest()})

    def original(path, relative, source=None):
        write(relative, path.read_bytes(), source or path.relative_to(root).as_posix())

    def tree(folder, relative, inline=False):
        if not folder.is_dir():
            raise RuntimeError(f"Missing corresponding dependency source: {folder}")
        for path in sorted(folder.rglob("*")):
            if not path.is_file() or ".git" in path.parts or path.is_symlink():
                continue
            suffix = path.suffix.lower()
            if path.stat().st_size and LICENSE_NAME.match(path.name) and suffix not in {".c", ".h", ".cpp", ".hpp", ".py", ".sh"}:
                original(path, relative + "/" + path.relative_to(folder).as_posix())
        if inline:
            notices, seen = [], set()
            for path in sorted(folder.rglob("*")):
                if not path.is_file() or path.suffix.lower() not in {".c", ".h", ".cpp", ".hpp"}:
                    continue
                for match in COMMENT.finditer(path.read_text(encoding="utf-8", errors="strict")):
                    text = match.group()
                    if NOTICE_WORDS.search(text) and text not in seen:
                        seen.add(text)
                        notices.append("Original comment from " + path.relative_to(root).as_posix()
                                       + "\n\n" + text + "\n")
            if notices:
                write(relative + "/SOURCE-NOTICES.txt", "\n".join(notices).encode("utf-8"),
                      folder.relative_to(root).as_posix() + " (original source comments)")

    for relative, destination in [
        ("LICENSE", "gtav-recomp-GPL-3.0.txt"),
        ("rexglue-sdk/LICENSE", "ReXGlue-SDK.txt"),
        ("thirdparty/XenosRecomp/LICENSE.md", "XenosRecomp.txt"),
        ("thirdparty/plume/LICENSE", "Plume.txt"),
        ("thirdparty/libadrenotools/LICENSE", "libadrenotools.txt"),
        ("thirdparty/libadrenotools/lib/linkernsbypass/LICENSE", "liblinkernsbypass.txt"),
        ("rexglue-sdk/tools/binutils/LICENSE", "binutils-GPL.txt"),
    ]:
        original(root / relative, destination)
    for component in SDK_COMPONENTS:
        tree(root / "rexglue-sdk/thirdparty" / component, "sdk/" + component,
             component in INLINE_COMPONENTS)
    for component in XR_COMPONENTS:
        tree(root / "thirdparty/XenosRecomp/thirdparty" / component, "xenosrecomp/" + component,
             component == "smol-v")
    for component in PLUME_COMPONENTS:
        tree(root / "thirdparty/plume/contrib" / component, "plume/" + component)
    # These exact compiler-version licence texts are vendored, with their
    # official source URLs and content hashes. Packaging has no network code.
    vendored = root / "tools/thor/licenses"
    sources = json.loads((vendored / "sources.json").read_text())
    for name, provenance in sorted(sources.items()):
        path = vendored / name
        data = path.read_bytes()
        if hashlib.sha256(data).hexdigest() != provenance["sha256"]:
            raise RuntimeError(f"Vendored licence hash mismatch: {name}")
        write("compiler-and-vendored/" + name, data, provenance["url"])
    original(vendored / "sources.json", "compiler-and-vendored/sources.json")
    original(ndk / "toolchains/llvm/prebuilt/linux-x86_64/NOTICE", "Android-NDK-r29-NOTICE.txt",
             "Android NDK r29 toolchains/llvm/prebuilt/linux-x86_64/NOTICE")
    write("FFmpeg-Android-Relinking-NOTICE.txt", FFMPEG_NOTICE.encode("utf-8"), "this fork")
    write("README.txt", (
        "Original third-party licence and notice texts for the Thor Android fork.\n"
        "Some complete source trees include notices for optional or disabled components.\n"
        "The presence of a notice does not assert that the optional component is linked.\n"
        "INDEX.json records original source paths or URLs and hashes. Source comments\n"
        "containing embedded licence notices are preserved as SOURCE-NOTICES.txt.\n"
        "The complete corresponding source and build instructions accompany this APK.\n"
        "No game assets or original console executable are included.\n"
    ).encode("utf-8"), "this fork")
    (output / "INDEX.json").write_text(json.dumps(records, indent=2) + "\n", encoding="utf-8")
    return len(records) + 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--ndk", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    print(f"Preserved {collect(args.root.resolve(), args.ndk.resolve(), args.out.resolve())} third-party licence/notice files.")


if __name__ == "__main__":
    main()
