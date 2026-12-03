#!/usr/bin/env python3
"""Execute the APK's real ARM64 compiler/linker with QEMU user and AOSP Bionic.

This developer-only smoke test does not install or launch an Android app. It
does not emulate Android application linker namespaces, services, SELinux,
Vulkan, a Thor device or GTA V. Supply genuine local QEMU and Android Bionic
runtime files; this script downloads nothing and creates no game-derived data.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import time
import zipfile


def sha256(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apk", type=Path, required=True)
    parser.add_argument("--ndk", type=Path, required=True)
    parser.add_argument("--qemu", type=Path, required=True)
    parser.add_argument("--sysroot", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    apk, ndk, qemu, sysroot, out = [path.resolve() for path in
        (args.apk, args.ndk, args.qemu, args.sysroot, args.out)]
    out.mkdir(parents=True, exist_ok=True)
    libs = out / "apk-libs"
    libs.mkdir(exist_ok=True)
    report = {
        "scope": "Real ARM64 userspace compiler, linker, synthetic DSO call and installer dlopen under QEMU user with authentic AOSP Bionic.",
        "not_tested": ["Android APK installation or Activity/Service lifecycle", "Android app linker namespaces or SELinux", "Vulkan or graphics drivers", "GTA V code generation or gameplay", "AYN Thor performance, memory or temperature"],
        "apk_sha256": sha256(apk), "input_files": {}, "steps": [],
        "environment_note": "Bionic may report missing /linkerconfig/ld.config.txt; its userspace fallback is not a complete Android OS.",
    }
    needed = ("libclang_exe.so", "liblld_exe.so", "libc++_shared.so", "libgtav_setup.so")
    with zipfile.ZipFile(apk) as package:
        for name in needed:
            path = libs / name
            path.write_bytes(package.read("lib/arm64-v8a/" + name))
            path.chmod(0o700)
            report["input_files"]["apk:" + name] = sha256(path)
    required = (qemu, sysroot / "apex/com.android.runtime/bin/linker64",
                sysroot / "apex/com.android.runtime/lib64/bionic/libc.so",
                sysroot / "apex/com.android.runtime/lib64/bionic/libm.so",
                sysroot / "apex/com.android.runtime/lib64/bionic/libdl.so",
                sysroot / "system/lib64/liblog.so", sysroot / "system/lib64/libc++.so")
    for path in required:
        if not path.is_file():
            raise SystemExit(f"Required genuine local runtime file is missing: {path}")
        label = "qemu-aarch64" if path == qemu else "sysroot:" + path.relative_to(sysroot).as_posix()
        report["input_files"][label] = sha256(path)
    compiler = ndk / "toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android30-clang"
    report["input_files"]["ndk:source.properties"] = sha256(ndk / "source.properties")
    report["input_files"]["ndk:clang"] = sha256(compiler.resolve())
    library_path = ":".join(str(path) for path in
        (libs, sysroot / "apex/com.android.runtime/lib64/bionic", sysroot / "system/lib64"))
    emulate = [str(qemu), "-cpu", "max", "-L", str(sysroot), "-E", "LD_LIBRARY_PATH=" + library_path]
    environment = os.environ.copy()
    for name in ("LD_PRELOAD", "LD_LIBRARY_PATH"):
        environment.pop(name, None)

    def run(label, command, expected=None):
        started = time.monotonic()
        result = subprocess.run([str(item) for item in command], capture_output=True,
                                text=True, timeout=45, env=environment)
        record = {"name": label, "argv": [str(item) for item in command],
                  "exit_code": result.returncode, "seconds": round(time.monotonic() - started, 3),
                  "stdout": result.stdout, "stderr": result.stderr}
        report["steps"].append(record)
        if result.returncode != 0 or (expected is not None and expected not in result.stdout):
            raise RuntimeError(f"{label} failed: exit={result.returncode}, stderr={result.stderr.strip()}")
        print(f"PASS: {label} (exit 0)", flush=True)

    try:
        run("QEMU version", [qemu, "--version"])
        run("Packaged ARM64 clang version", emulate + [str(libs / needed[0]), "--version"], "clang version")
        run("Packaged ARM64 LLD GNU flavor version", emulate + [str(libs / needed[1]), "-flavor", "gnu", "--version"], "LLD")
        source = out / "probe.c"
        source.write_text("int thor_probe(int input) { return input * 3 + 7; }\n")
        obj, shared = out / "probe.o", out / "libthor_probe.so"
        obj.unlink(missing_ok=True)
        shared.unlink(missing_ok=True)
        run("Packaged ARM64 clang compiles original synthetic C", emulate + [str(libs / needed[0]),
            "--target=aarch64-linux-android30", "-ffreestanding", "-fPIC", "-fno-stack-protector",
            "-nostdinc", "-O2", "-c", str(source), "-o", str(obj)])
        response = out / "link.rsp"
        response.write_text('"' + str(obj).replace("\\", "\\\\").replace('"', '\\"') + '"\n')
        run("Packaged ARM64 LLD links response file with one worker", emulate + [str(libs / needed[1]),
            "-flavor", "gnu", "--threads=1", "-shared", "-soname", shared.name,
            "-z", "now", "-o", str(shared), "@" + str(response)])
        runner_source = out / "probe_runner.c"
        runner_source.write_text(r'''#include <dlfcn.h>
#include <stdio.h>
int main(int argc, char** argv) {
  if (argc < 2) return 2;
  void* module = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!module) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 3; }
  const char* name = argc > 2 ? argv[2] : "thor_probe";
  void* entry = dlsym(module, name);
  if (!entry) { fprintf(stderr, "dlsym: %s\n", dlerror()); return 4; }
  if (argc > 2) printf("Real Bionic dlopen/dlsym passed: %s\n", name);
  else {
    int result = ((int (*)(int))entry)(12);
    printf("ARM64 function result: %d\n", result);
    if (result != 43) return 5;
  }
  dlclose(module);
  return 0;
}
''')
        runner = out / "probe_runner"
        run("NDK cross-compiles actual ARM64 Bionic runner", [compiler, "-O2", runner_source, "-ldl", "-o", runner])
        run("Real Bionic dlopen and ARM64 function invocation", emulate + [str(runner), str(shared)], "ARM64 function result: 43")
        symbol = "Java_com_gtavrecomp_app_InstallJob_nativeBuildGame"
        run("Packaged installer RTLD_NOW relocation and JNI symbol lookup", emulate + [str(runner), str(libs / needed[3]), symbol],
            "Real Bionic dlopen/dlsym passed: " + symbol)
        report["generated_files"] = {path.name: sha256(path) for path in (source, obj, shared, response, runner_source, runner)}
        report["passed"] = True
    except (RuntimeError, subprocess.TimeoutExpired) as error:
        report["passed"] = False
        report["failure"] = str(error)
        raise
    finally:
        (out / "arm64-smoke-results.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
