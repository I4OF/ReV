#!/usr/bin/env python3
"""Compile unchanged Android source/resources and host-render its real Views.

Requires local Android SDK 35, JDK 21 and Robolectric 4.18 dependencies. No
downloads, app installation, native/game execution, or screenshot fabrication.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import zipfile


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--robolectric", type=Path, required=True,
                        help="Local directory containing lib/*.jar and runtime/android-all-instrumented-15-robolectric-14663667-2-i7.jar")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    root, sdk, robo = args.root.resolve(), args.sdk.resolve(), args.robolectric.resolve()
    work = root / "build/thor/ui-render"
    output = (args.out or work / "renders").resolve()
    work.mkdir(parents=True, exist_ok=True)
    output.mkdir(parents=True, exist_ok=True)
    for pattern in ("host-*.png", "host-*.views.txt", "render-provenance.json"):
        for old in output.glob(pattern): old.unlink()
    sdk_provenance = json.loads((robo / "runtime/sdk-provenance.json").read_text())
    if digest(robo / "runtime" / sdk_provenance["file"]) != sdk_provenance["sha256"]:
        raise RuntimeError("Robolectric Android runtime differs from its recorded checksum.")
    for name in ("classes", "generated", "test-classes"):
        folder = work / name
        if folder.exists(): shutil.rmtree(folder)
        folder.mkdir()
    bt, android = sdk / "build-tools/35.0.0", sdk / "platforms/android-35/android.jar"
    app = root / "tools/android/app"
    commands = []
    log_path = work / "render.log"
    java = shutil.which("java") or "/usr/bin/java"
    compiler = [java, "--module", "jdk.compiler/com.sun.tools.javac.Main", "-encoding", "UTF-8", "-source", "17", "-target", "17"]
    def run(command):
        command = [str(item) for item in command]
        commands.append(command)
        result = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT)
        log.flush()
        if result.returncode: raise RuntimeError(f"Command failed with exit {result.returncode}; see {log_path}")
    with log_path.open("w") as log:
        run([bt / "aapt2", "compile", "--dir", app / "res", "-o", work / "resources.zip"])
        run([bt / "aapt2", "link", "-I", android, "--manifest", app / "AndroidManifest.xml", "--java", work / "generated",
             "--min-sdk-version", "30", "--target-sdk-version", "34", work / "resources.zip", "-o", work / "resources.apk"])
        authored = sorted((app / "java").rglob("*.java"))
        authored += sorted((root / "rexglue-sdk/thirdparty/sdl3/android-project/app/src/main/java").rglob("*.java"))
        sources = authored + sorted((work / "generated").rglob("*.java"))
        source_args = work / "sources.args"
        source_args.write_text("\n".join('"' + str(path).replace("\\", "\\\\").replace('"', '\\"') + '"' for path in sources))
        run(compiler + ["-classpath", android, "-d", work / "classes", "@" + str(source_args)])
        libraries = sorted((robo / "lib").glob("*.jar"))
        aar_classes = work / "aar-classes"
        aar_classes.mkdir(exist_ok=True)
        for archive in sorted((robo / "lib").glob("*.aar")):
            name = archive.stem + "-classes.jar"
            if not any(path.name == name for path in libraries):
                with zipfile.ZipFile(archive) as source:
                    target = aar_classes / name
                    target.write_bytes(source.read("classes.jar"))
                    libraries.append(target)
        if not libraries: raise RuntimeError("No local Robolectric dependencies found.")
        classpath = os.pathsep.join(str(path) for path in [work / "classes", work / "test-classes", android] + libraries)
        test_source = root / "tests/android/ThorUiRenderTest.java"
        run(compiler + ["-classpath", classpath, "-d", work / "test-classes", test_source])
        config = work / "test-classes/com/android/tools/test_config.properties"
        config.parent.mkdir(parents=True, exist_ok=True)
        config.write_text("android_merged_manifest=" + str(app / "AndroidManifest.xml") + "\n"
            + "android_resource_apk=" + str(work / "resources.apk") + "\nandroid_custom_package=dev.thor.gtav\n")
        run([java, "-Xmx2g", "-Djava.awt.headless=true", "-Drobolectric.offline=true",
             "-Drobolectric.dependency.dir=" + str(robo / "runtime"), "-Dthor.ui.render.output=" + str(output),
             "-classpath", classpath, "org.junit.runner.JUnitCore", "com.gtavrecomp.app.ThorUiRenderTest"])
    report = {"scope": "Actual Android Java Views host-rendered with Robolectric native graphics; no device/APK/native/game execution.",
        "robolectric_version": "4.18", "sdk": 35, "commands": commands,
        "source_files": {path.relative_to(root).as_posix(): digest(path) for path in authored + [test_source]},
        "manifest_sha256": digest(app / "AndroidManifest.xml"),
        "resource_files": {path.relative_to(app / "res").as_posix(): digest(path) for path in sorted((app / "res").rglob("*")) if path.is_file()},
        "developer_dependency_files": {path.name: digest(path) for path in libraries},
        "android_runtime": sdk_provenance,
        "renders": {path.name: digest(path) for path in sorted(output.glob("*.png"))},
        "passed": True}
    (output / "render-provenance.json").write_text(json.dumps(report, indent=2) + "\n")
    print(log_path.read_text())
    print(f"Actual host-rendered UI evidence: {output}")


if __name__ == "__main__": main()
