#!/usr/bin/env python3
"""Check ELF architecture, dependency closure and game-code-free host packaging.

This is a static link/package check, not evidence that GTA V runs on hardware.
Game symbol imports declared by gen_interface.py are intentionally unresolved
until the user's phone generates libgtav_game.so from the user's own discs.
"""
import argparse
import re
import subprocess
from pathlib import Path


def nm(tool, path, defined):
    command = [str(tool), "--dynamic", "--defined-only" if defined else "--undefined-only",
               "--format=posix", str(path)]
    output = subprocess.check_output(command, text=True)
    result = set()
    for line in output.splitlines():
        fields = line.split()
        if len(fields) >= 2 and (defined or fields[1] == "U"):
            result.add(fields[0].split("@", 1)[0])
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ndk", type=Path, required=True)
    parser.add_argument("--libs", type=Path, required=True)
    parser.add_argument("--interface", type=Path, required=True)
    args = parser.parse_args()
    tools = args.ndk / "toolchains/llvm/prebuilt/linux-x86_64/bin"
    nm_tool, readelf = tools / "llvm-nm", tools / "llvm-readelf"
    libs = sorted(args.libs.glob("*.so"))
    if not libs:
        raise SystemExit("No packaged native libraries found.")
    exports = {}
    dependencies = {}
    for library in libs:
        with library.open("rb") as source:
            head = source.read(64)
        if head[:6] != b"\x7fELF\x02\x01" or int.from_bytes(head[18:20], "little") != 183:
            raise SystemExit(f"Not a little-endian ARM64 ELF binary: {library}")
        defined = nm(nm_tool, library, True)
        if any(re.fullmatch(r"__imp__sub_[0-9A-Fa-f]{8}", symbol) for symbol in defined):
            raise SystemExit(f"Recompiled original game functions must not be packaged: {library.name}")
        exports[library.name] = defined
        dynamic = subprocess.check_output([str(readelf), "--dynamic", str(library)], text=True)
        dependencies[library.name] = re.findall(r"\(NEEDED\).*?\[([^\]]+)\]", dynamic)
    system = args.ndk / "toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/lib/aarch64-linux-android/30"
    system_names = set()
    for library in sorted(system.glob("*.so")):
        with library.open("rb") as source:
            if source.read(4) != b"\x7fELF":
                continue
        system_names.add(library.name)
        exports[library.name] = nm(nm_tool, library, True)
    guest = set(re.findall(r"^\s+([A-Za-z_][A-Za-z_0-9]*);", args.interface.read_text(), re.M))
    allowed_names = system_names | {library.name for library in libs}
    problems = []
    for library in libs:
        missing_deps = set(dependencies[library.name]) - allowed_names
        if missing_deps:
            problems.append(f"{library.name}: missing DT_NEEDED libraries: {sorted(missing_deps)}")
        # Do not resolve a runtime import using an unrelated executable's
        # exports merely because both files happen to be in the same APK.
        closure, visited, pending = set(), set(), [library.name]
        while pending:
            name = pending.pop()
            if name in visited:
                continue
            visited.add(name)
            closure.update(exports.get(name, set()))
            pending.extend(dependencies.get(name, []))
        missing = nm(nm_tool, library, False) - closure - guest
        if missing:
            problems.append(f"{library.name}: unresolved non-game symbols: {sorted(missing)}")
    if problems:
        raise SystemExit("\n".join(problems))
    print(f"Static ELF check passed: {len(libs)} ARM64 binaries, complete declared dependencies, "
          f"{len(guest)} permitted on-device game imports; no original recompiled game functions defined.")


if __name__ == "__main__":
    main()
