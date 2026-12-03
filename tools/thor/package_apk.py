#!/usr/bin/env python3
"""Build and sign the real Android runtime fork without Gradle or network calls.

Consumes authenticated upstream compiler/runtime binaries, freshly source-built
native integration libraries, the actual SDL Java application and the on-device
build kit. No game library, game executable, disc, game asset or translated game
shader may enter the distributable. This script does not perform gameplay tests.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import xml.etree.ElementTree as ET
import zipfile

from prepare_sdk_imports import LIBRARIES, UPSTREAM_APK_SHA256, digest
from collect_licenses import collect as collect_licenses
from record_native_build import make_receipt

DRIVER_LIBRARIES = {"libgtav_driver.so", "libmain_hook.so", "libhook_impl.so",
                    "libfile_redirect_hook.so", "libgsl_alloc_hook.so"}


def run(*args, **kwargs):
    return subprocess.run([str(arg) for arg in args], check=True, **kwargs)


def archive_write(archive, name, data, compressed=True):
    info = zipfile.ZipInfo(name, (2026, 11, 24, 0, 0, 0))
    info.compress_type = zipfile.ZIP_DEFLATED if compressed else zipfile.ZIP_STORED
    info.external_attr = (0o100755 if name.endswith(".so") else 0o100644) << 16
    archive.writestr(info, data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--build", type=Path)
    parser.add_argument("--sdk", type=Path, default=os.environ.get("ANDROID_SDK_ROOT", os.environ.get("ANDROID_HOME")))
    parser.add_argument("--ndk", type=Path, default=os.environ.get("ANDROID_NDK_HOME"))
    parser.add_argument("--ecj", type=Path, default=os.environ.get("THOR_ECJ_JAR"))
    parser.add_argument("--extra-native-dir", type=Path, action="append", default=[])
    parser.add_argument("--rebuilt-sdk-dir", type=Path, default=os.environ.get("THOR_REBUILT_SDK_DIR"),
                        help="Explicit locally rebuilt SDK directory, also supplied to build_native.sh.")
    parser.add_argument("--keystore", type=Path, default=os.environ.get("THOR_SIGNING_KEYSTORE"))
    parser.add_argument("--alias", default=os.environ.get("THOR_SIGNING_ALIAS", "thor-prototype"))
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    root = args.root.resolve()
    build = (args.build or root / "build/thor").resolve()
    output = (args.out or root / "dist/Thor-GTAV-Native-0.5.0-thor3.apk").resolve()
    if not args.sdk or not args.ndk:
        raise SystemExit("Set ANDROID_SDK_ROOT and ANDROID_NDK_HOME (or --sdk/--ndk).")
    sdk, ndk = args.sdk.resolve(), args.ndk.resolve()
    bt = sdk / "build-tools/35.0.0"
    android = sdk / "platforms/android-35/android.jar"
    native_tools = ndk / "toolchains/llvm/prebuilt/linux-x86_64/bin"
    app = root / "tools/android/app"
    native = build / "native"
    manifest = app / "AndroidManifest.xml"
    android_ns = "{http://schemas.android.com/apk/res/android}"
    xml = ET.parse(manifest).getroot()
    application = xml.find("application")
    if application is None or application.get(android_ns + "debuggable") != "false":
        raise SystemExit('The distributable manifest must explicitly set android:debuggable="false".')
    if application.get(android_ns + "extractNativeLibs") != "true":
        raise SystemExit("On-device compiler executables require extractNativeLibs=true.")
    permissions = {item.get(android_ns + "name") for item in xml if item.tag.startswith("uses-permission")}
    forbidden = {"android.permission.INTERNET", "android.permission.ACCESS_NETWORK_STATE",
                 "android.permission.MANAGE_EXTERNAL_STORAGE", "android.permission.READ_EXTERNAL_STORAGE",
                 "android.permission.WRITE_EXTERNAL_STORAGE", "android.permission.REQUEST_INSTALL_PACKAGES",
                 "android.permission.SYSTEM_ALERT_WINDOW", "android.permission.WRITE_SECURE_SETTINGS"}
    if permissions & forbidden or any("READ_MEDIA_" in p for p in permissions if p):
        raise SystemExit(f"Forbidden network/storage/developer permission: {sorted(permissions & forbidden)}")
    min_api = int(xml.find("uses-sdk").get(android_ns + "minSdkVersion", "30"))
    target_api = int(xml.find("uses-sdk").get(android_ns + "targetSdkVersion", "34"))
    if min_api < 30 or target_api > 35:
        raise SystemExit("This packaging tool requires min API >=30 and target API <=35.")
    for path in [android, bt / "aapt2", bt / "d8", bt / "apksigner", native / "libgtav_fast.so",
                 native / "libgtav_setup.so", native / "libmain.so", build / "upstream-kit.zip"]:
        if not path.is_file():
            raise SystemExit(f"Required build input missing: {path}")
    if not args.keystore or not args.keystore.is_file():
        raise SystemExit("Supply an existing private signing keystore via --keystore or THOR_SIGNING_KEYSTORE.")
    if "THOR_KEYSTORE_PASSWORD" not in os.environ:
        raise SystemExit("Set THOR_KEYSTORE_PASSWORD; the signing key and its password are never put in the APK.")
    imports = json.loads((build / "upstream-binaries.json").read_text())
    receipt_path = build / "native-build-receipt.json"
    if not receipt_path.is_file() or json.loads(receipt_path.read_text()) != make_receipt(build):
        raise SystemExit("Native build/SDK hashes are stale. Run tools/thor/build_native.sh before packaging.")
    for name, expected in imports["native_libraries"].items():
        if digest(build / "sdk-import/lib" / name) != expected:
            raise SystemExit(f"Imported SDK library changed after the native build: {name}")
    relinked_sdk = imports.get("rebuilt_sdk")
    if relinked_sdk:
        if not args.rebuilt_sdk_dir:
            raise SystemExit("This host was built against a replacement SDK. Pass --rebuilt-sdk-dir or THOR_REBUILT_SDK_DIR explicitly.")
        for name, expected in relinked_sdk["libraries"].items():
            path = args.rebuilt_sdk_dir / name
            if not path.is_file() or digest(path) != expected:
                raise SystemExit(f"Replacement SDK differs from the completed host build: {name}; rebuild the host first.")
    elif args.rebuilt_sdk_dir:
        raise SystemExit("The host was built against the original SDK. Rebuild with THOR_REBUILT_SDK_DIR before packaging a replacement.")
    signing_env = os.environ.copy()
    signing_env.setdefault("THOR_KEY_PASSWORD", signing_env["THOR_KEYSTORE_PASSWORD"])
    work = build / "apk"
    if work.exists():
        shutil.rmtree(work)
    for directory in [work / "classes", work / "generated", work / "dex", work / "assets", work / "lib/arm64-v8a"]:
        directory.mkdir(parents=True, exist_ok=True)
    staged_libs = work / "lib/arm64-v8a"
    for name in LIBRARIES:
        shutil.copy2(build / "sdk-import/lib" / name, staged_libs / name)
    rebuilt = {"libgtav_fast.so", "libgtav_setup.so", "libmain.so"}
    for name in rebuilt:
        run(native_tools / "llvm-strip", "--strip-debug", "-o", staged_libs / name, native / name)
    if not args.extra_native_dir:
        for name in sorted(DRIVER_LIBRARIES):
            source = native / name if name == "libgtav_driver.so" else native / "adrenotools/src/hook" / name
            if not source.is_file():
                raise SystemExit(f"Missing source-built graphics-driver module: {source}")
            run(native_tools / "llvm-strip", "--strip-debug", "-o", staged_libs / name, source)
            rebuilt.add(name)
    for directory in args.extra_native_dir:
        for path in sorted(directory.glob("*.so")):
            if path.name not in DRIVER_LIBRARIES:
                raise SystemExit(f"Unrecognised extra library: {path.name}")
            if path.name in rebuilt:
                raise SystemExit(f"Duplicate native input: {path.name}")
            run(native_tools / "llvm-strip", "--strip-debug", "-o", staged_libs / path.name, path)
            rebuilt.add(path.name)
    present_drivers = {p.name for p in staged_libs.glob("*.so")} & DRIVER_LIBRARIES
    if present_drivers and present_drivers != DRIVER_LIBRARIES:
        raise SystemExit(f"Incomplete graphics-driver module: missing {sorted(DRIVER_LIBRARIES - present_drivers)}")
    run(sys.executable, root / "tools/thor/verify_native.py", "--ndk", ndk,
        "--libs", staged_libs, "--interface", native / "game_interface/gtav_game.exports")

    # Every added TU27 game call must be assigned to an on-device compilation
    # unit. This catches a host/interface edit that the shipped codegen
    # partition manifest would otherwise fail to materialise at setup time.
    game_imports = {address.upper() for address in re.findall(r"^\s+(?:__imp__)?sub_([0-9A-Fa-f]{8});",
                                 (native / "game_interface/gtav_game.exports").read_text(), re.M)}
    partitions = json.loads((root / "tools/game_dll/codegen.partition.json").read_text())["assignments"]
    missing_imports = game_imports - {address.upper() for address in partitions}
    if missing_imports:
        raise SystemExit(f"Game imports missing from on-device codegen partitions: {sorted(missing_imports)}")
    print(f"Codegen partition coverage passed: {len(game_imports)} imported game functions assigned.", flush=True)

    replacements = {
        "android/interface/gtav_hooks.h": native / "game_interface/gtav_hooks.h",
        "android/interface/gtav_game.exports": native / "game_interface/gtav_game.exports",
        "tools/game_dll/gtav_manifest.toml": root / "gtav/gtav_manifest.toml",
        "tools/game_dll/codegen.partition.json": root / "tools/game_dll/codegen.partition.json",
        "tools/game_dll/expected.txt": root / "tools/release/expected.txt",
    }
    for name in ["gtav_pch.h", "layout_check.h", "game_dll.cpp", "gprlr_inline.h", "include/stdlib.h", "include/malloc.h"]:
        replacements["tools/game_dll/fs/" + name] = root / "gtav/fs" / name
    with zipfile.ZipFile(build / "upstream-kit.zip") as source, zipfile.ZipFile(work / "assets/kit.zip", "w") as target:
        seen = set()
        for item in source.infolist():
            if item.is_dir():
                continue
            name = item.filename
            if name.startswith("/") or ".." in Path(name).parts or name in seen:
                raise SystemExit("Invalid or duplicate kit path.")
            seen.add(name)
            data = replacements[name].read_bytes() if name in replacements else source.read(name)
            archive_write(target, name, data)
        for name, path in replacements.items():
            if name not in seen:
                archive_write(target, name, path.read_bytes())
    (work / "assets/THOR-LICENSE.txt").write_bytes((root / "LICENSE").read_bytes())
    artwork_notice = root / "tools/android/artwork/NOTICE.txt"
    if artwork_notice.is_file():
        shutil.copy2(artwork_notice, work / "assets/THOR-ARTWORK-NOTICE.txt")
    (work / "assets/THOR-NOTICE.txt").write_text(
        "Experimental Thor fork of andrewnakas/gtav-recomp v0.5.0-android.\n"
        "Original source and contributions remain under their respective licences.\n"
        "GPL-3.0-or-later applies to gtav-recomp and this fork.\n"
        "No Rockstar or Microsoft game assets, executables, recompiled game library or game shaders are included.\n"
        "Game-derived output is created only on the user's device from the user's game.\n"
        "Source, build scripts and corresponding dependency source accompany the distributable.\n"
        "Upstream: https://github.com/andrewnakas/gtav-recomp\n", encoding="utf-8")
    license_count = collect_licenses(root, ndk, work / "assets/THIRD_PARTY_LICENSES")
    print(f"Preserved {license_count} third-party licence/notice files in APK assets.", flush=True)
    link = [bt / "aapt2", "link", "-I", android, "--manifest", manifest,
            "--java", work / "generated", "--min-sdk-version", str(min_api),
            "--target-sdk-version", str(target_api), "-A", work / "assets", "-o", work / "base.apk"]
    if (app / "res").is_dir():
        run(bt / "aapt2", "compile", "--dir", app / "res", "-o", work / "resources.zip")
        link.append(work / "resources.zip")
    run(*link)
    sources = sorted((app / "java").rglob("*.java"))
    sources += sorted((root / "rexglue-sdk/thirdparty/sdl3/android-project/app/src/main/java").rglob("*.java"))
    sources += sorted((work / "generated").rglob("*.java"))
    source_args = work / "sources.args"
    source_args.write_text("\n".join('"' + str(path).replace("\\", "\\\\").replace('"', '\\"') + '"' for path in sources))
    if shutil.which("javac"):
        compiler_name = "javac --release 17"
        run("javac", "--release", "17", "-encoding", "UTF-8", "-classpath", android,
            "-d", work / "classes", "@" + str(source_args))
    elif subprocess.run(["java", "--module", "jdk.compiler/com.sun.tools.javac.Main", "-version"],
                        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0:
        # Debian's runtime contains the real javac module even without the javac
        # executable or ct.sym. Android APIs still come from the genuine SDK JAR.
        compiler_name = "jdk.compiler javac module, source/target 17"
        run("java", "--module", "jdk.compiler/com.sun.tools.javac.Main", "-encoding", "UTF-8",
            "-source", "17", "-target", "17", "-classpath", android,
            "-d", work / "classes", "@" + str(source_args))
    elif args.ecj:
        # The application uses Java 8 syntax. This mode avoids ECJ's module
        # ambiguity between java.base and Android's platform-library stubs.
        compiler_name = "Eclipse ECJ source/target 8"
        run("java", "-jar", args.ecj, "-encoding", "UTF-8", "-source", "8", "-target", "8",
            "-classpath", android, "-d", work / "classes", "@" + str(source_args))
    else:
        raise SystemExit("No Java compiler found: install a JDK, use a runtime with jdk.compiler, or set THOR_ECJ_JAR.")
    with zipfile.ZipFile(work / "classes.jar", "w", zipfile.ZIP_DEFLATED) as classes:
        for path in sorted((work / "classes").rglob("*.class")):
            classes.write(path, path.relative_to(work / "classes").as_posix())
    run(bt / "d8", "--release", "--min-api", str(min_api), "--lib", android,
        "--output", work / "dex", work / "classes.jar")
    with zipfile.ZipFile(work / "base.apk") as source, zipfile.ZipFile(work / "unsigned.apk", "w") as target:
        for item in source.infolist():
            target.writestr(item, source.read(item.filename))
        for path in sorted((work / "dex").glob("*.dex")):
            archive_write(target, path.name, path.read_bytes())
        for path in sorted(staged_libs.glob("*.so")):
            archive_write(target, "lib/arm64-v8a/" + path.name, path.read_bytes(), compressed=False)
    run(bt / "zipalign", "-f", "-P", "16", "4", work / "unsigned.apk", work / "aligned.apk")
    output.parent.mkdir(parents=True, exist_ok=True)
    signed = work / "signed.apk"
    run(bt / "apksigner", "sign", "--ks", args.keystore, "--ks-key-alias", args.alias,
        "--ks-pass", "env:THOR_KEYSTORE_PASSWORD", "--key-pass", "env:THOR_KEY_PASSWORD",
        "--v1-signing-enabled", "false", "--v2-signing-enabled", "true", "--v3-signing-enabled", "true",
        "--v4-signing-enabled", "false", "--out", signed, work / "aligned.apk", env=signing_env)
    run(bt / "apksigner", "verify", "--verbose", signed)
    run(bt / "zipalign", "-c", "-P", "16", "4", signed)
    shutil.copy2(signed, output)
    sha = digest(output)
    output.with_suffix(".apk.sha256").write_text(sha + "  " + output.name + "\n", encoding="ascii")
    provenance = {
        "apk_sha256": sha, "upstream_release": "v0.5.0-android",
        "package": xml.get("package"),
        "version_code": int(xml.get(android_ns + "versionCode")),
        "version_name": xml.get(android_ns + "versionName"),
        "upstream_apk_sha256": UPSTREAM_APK_SHA256,
        "sdk_mode": "explicit locally rebuilt SDK override" if relinked_sdk else "authenticated original SDK",
        "rebuilt_sdk_hashes": relinked_sdk["libraries"] if relinked_sdk else {},
        "native_build_receipt_sha256": digest(receipt_path),
        "min_sdk": min_api, "target_sdk": target_api,
        "java_compiler": compiler_name,
        "manifest_sha256": digest(manifest),
        "java_source_files": {path.relative_to(root).as_posix(): digest(path)
                              for path in sources if not path.is_relative_to(work)},
        "app_resource_files": {path.relative_to(app / "res").as_posix(): digest(path)
                               for path in sorted((app / "res").rglob("*")) if path.is_file()},
        "third_party_license_files": license_count,
        "permissions": sorted(p for p in permissions if p),
        "native_libraries": {path.name: {"sha256": digest(path), "source_rebuilt": path.name in rebuilt,
                             "origin": "fork native build" if path.name in rebuilt else
                                       "explicit local SDK replacement" if relinked_sdk and path.name in relinked_sdk["libraries"] else
                                       "authenticated upstream APK"}
                             for path in sorted(staged_libs.glob("*.so"))},
        "game_library_included": False, "gameplay_tested": False,
        "package_checks": ["Java compilation", "Android resource compilation/linking", "ARM64 ELF dependency/symbol closure", "Game import codegen partition coverage", "APK v3 signature", "16 KiB ZIP alignment"],
    }
    output.with_suffix(".build.json").write_text(json.dumps(provenance, indent=2) + "\n")
    print(f"Built {output} ({output.stat().st_size:,} bytes)\nSHA-256 {sha}")


if __name__ == "__main__":
    main()
