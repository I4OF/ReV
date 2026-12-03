# Building the Thor native Android fork

These are **developer build tools for the APK**. The person installing the APK does not run them: the APK already contains ARM64 code generation, Clang, LLD, XenosRecomp and DXC tools, and prepares the user's game locally on Android.

The build consumes no GTA V disc, executable, game asset, generated game code or translated game shader. The game's `libgtav_game.so` is generated later on the Android device from the user's own media.

## Required local inputs

- This fork's source, including the corresponding `rexglue-sdk`, `thirdparty/XenosRecomp` and `thirdparty/plume` source trees and release patches.
- The vendored `thirdparty/libadrenotools` source and submodule supplied with this fork.
- Original [v0.5.0-android GTAV.apk](https://github.com/andrewnakas/gtav-recomp/releases/tag/v0.5.0-android). The scripts require the published SHA-256 `0856e2fc8cfebc610b1af0ed52d3f3f9fe7ce3180ee8184de58cb6b7adfbe615`.
- Android NDK **r29 / 29.0.14206865** for Linux x86-64. Its official ZIP SHA-1 is `87e2bb7e9be5d6a1c6cdf5ec40dd4e0c6d07c30b`; observed SHA-256 is `4abbbcdc842f3d4879206e9695d52709603e52dd68d3c1fff04b3b5e7a308ecf`.
- CMake **3.25 or newer**, Ninja, Python 3 and a working host C/C++ compiler. Tested with CMake 3.31.6, Ninja 1.12.1 and GCC 14.2.
- Android platform **35** and build tools **35.0.0**.
- JDK with `javac`, or Java 21 with its `jdk.compiler` module. The packager can invoke the genuine compiler module when the `javac` command is absent. A local Eclipse ECJ JAR is also supported as a fallback, using Java 8 source compatibility.
- An independently created signing key, kept outside the source and distribution folders.

The complete upstream source archive accompanying the release has SHA-256 `f0b17693a2d4e19db1f0dad0f5e18281e8c4ad0fd9aa95cfe44aaedf9ce1cc9e`. Its `SOURCE.txt` identifies the release patches and dependency versions. Preserve its licences and source when redistributing a fork.

The scripts perform no network calls. Obtain the developer tools and authenticated upstream input separately before running them.

## Build native code

From this repository's root, set the paths for your machine:

```bash
export ANDROID_NDK_HOME=/absolute/path/to/android-ndk-r29
export ANDROID_SDK_ROOT=/absolute/path/to/android-sdk
export THOR_UPSTREAM_APK=/absolute/path/to/original/GTAV.apk
export THOR_CMAKE=/absolute/path/to/cmake
export THOR_NINJA=/absolute/path/to/ninja
export THOR_BUILD_JOBS=3

tools/thor/build_native.sh
```

The script verifies the original APK, imports its exact SDK/compiler libraries and builds the native host, renderer, installer, JNI bridge and custom-driver loader from the corresponding source. It also builds the host SPIR-V assembler/disassembler used to compile this application's original interface shaders. **Game shaders are translated later on Android.**

Native outputs, the generated game-hook interface and compiler commands are under `build/thor/native`. The generated import prefix is under `build/thor/sdk-import`; it points to the matching SDK headers and the authenticated runtime binaries. It does not substitute empty libraries or API stubs.

By default the authenticated SDK binary is reused to avoid rebuilding the SDK, FFmpeg and LLVM during each frontend change. Do not silently substitute binaries from another release. An explicit local replacement path supports modifying and relinking the supplied SDK and FFmpeg source while retaining this fork's UI, described below.

### Relink a locally modified SDK or FFmpeg

The complete corresponding patched SDK and FFmpeg source accompany this fork. Modify FFmpeg in `rexglue-sdk/thirdparty/FFmpeg`, then rebuild its Android ARM64 SDK using the portable `tools/thor/rebuild_sdk.sh` helper and the supplied Android FFmpeg overlay. It consumes local developer tool paths without requiring the original developer's shell profile. Use the same SDK version, matching source headers and NDK r29. The original `tools/android/build_sdk.sh` remains available as a reference.

Put the rebuilt `librexruntime.so` and `librexgpu-xenos.so` in one directory. A rebuilt codegen executable can also be supplied there under the Android packaging name `librexglue_exe.so`. Then run:

```bash
export THOR_REBUILT_SDK_DIR=/absolute/path/to/rebuilt-sdk-libraries
tools/thor/build_native.sh
python3 tools/thor/package_apk.py
```

The rest of the SDK/compiler tools still come from the authenticated release APK. The explicit replacement libraries must be ARM64 ELF binaries. The native host is built against the replacement SDK, and a build receipt binds the completed host, generated game interface and SDK hashes. Packaging refuses a changed SDK or stale native receipt, verifies the full native dependency and strong-symbol closure, and records replacement hashes and provenance. A missing replacement symbol is a build/package failure. These static checks do not prove runtime ABI or gameplay correctness; test the modified build on hardware.

The packager also accepts `--rebuilt-sdk-dir` instead of the environment variable, but the same replacement inputs must have been used in the completed native build. Sign the replacement APK with your own key. No original private signing key or proprietary application object file is required. The original general-purpose `tools/android` scripts and all editable fork sources are supplied as well.

To return to the authenticated SDK, unset `THOR_REBUILT_SDK_DIR` and rebuild the native host before packaging.

## Sign and package

Use your own keystore outside this repository. For example, create one using `keytool -genkeypair`, which prompts for its credentials. Keep the same key for later updates. The public upstream APK has a different signing key and cannot be updated by this fork's signature.

```bash
export THOR_SIGNING_KEYSTORE=/absolute/private/path/to/thor-release.jks
export THOR_SIGNING_ALIAS=your-signing-alias
read -rsp 'Keystore password: ' THOR_KEYSTORE_PASSWORD
export THOR_KEYSTORE_PASSWORD
# If the key password differs, set THOR_KEY_PASSWORD separately.

# Optional fallback if no javac command or jdk.compiler module is available:
export THOR_ECJ_JAR=/absolute/path/to/ecj.jar

python3 tools/thor/package_apk.py
unset THOR_KEYSTORE_PASSWORD THOR_KEY_PASSWORD
```

The packager compiles the actual application and SDL Java sources, installs freshly generated hook/export lists into the on-device kit, includes the original ARM64 compiler tools and rebuilt native libraries, aligns the APK, signs it and verifies its signature. It rejects network, unrestricted storage and developer permissions, and requires a non-debuggable manifest with extracted native libraries so Android can execute the bundled toolchain.

Outputs are:

- `dist/Thor-GTAV-Native-0.5.0-thor3.apk`
- `dist/Thor-GTAV-Native-0.5.0-thor3.apk.sha256`
- `dist/Thor-GTAV-Native-0.5.0-thor3.build.json`

The build JSON records packaged native-library hashes and identifies which binaries were rebuilt from source. Signing material is never included in these outputs.

The thor3 metadata also records the exact manifest, Java source and Android resource hashes. Launcher resources include the generated custom icon at five legacy densities, adaptive icons for Android 8+, a monochrome layer for Android 13 themed icons, and the compressed custom Los Santos backdrop. Original generated artwork and its provenance are retained in `tools/android/artwork`; `make_launcher_icons.sh` and `make_launcher_backdrop.sh` perform only ordinary asset scaling/wrapping/compression using ImageMagick 7. The artwork notice is also included inside the APK.

`collect_licenses.py` embeds original dependency licence and notice texts under `assets/THIRD_PARTY_LICENSES`, including FFmpeg's LGPL text and an Android relinking notice, libadrenotools and liblinkernsbypass, Plume, XenosRecomp, SDL, ReXGlue's dependencies, and the original LLVM 19.1.5 / DirectXShaderCompiler 416fab6b5 licences. The small compiler licence files are vendored in `tools/thor/licenses` with official source URLs and content hashes. The collector and packager perform no downloads.

## What the checks prove

`verify_native.py` checks ARM64 ELF architecture, declared native dependencies, strong symbol resolution against the packaged binaries and Android API 30 libraries, and absence of defined original recompiled game-function symbols. Explicit game imports generated by the host build are allowed to remain unresolved until the user's game library is built on Android.

The packager also checks that every imported TU27 game function is present in the on-device codegen partition manifest. It checks Java compilation, native library closure, APK signature and ZIP alignment. These checks do **not** prove installation, on-device game compilation, gameplay, thermal performance or controller behaviour on a Thor. Those acceptance tests require the target hardware and the user's game files.

### Optional ARM64 userspace execution smoke test

`arm64_smoke.py` runs the APK's actual ARM64 Clang and LLD under QEMU user with genuine Android Bionic. It compiles a small original C function, links a shared library using a response file and `--threads=1`, loads and calls that function, and checks that the packaged installer relocates with `RTLD_NOW` and exposes its JNI entry. The synthetic function must return 43; no game code, replacement runtime stubs or generated GTA V library are used.

Supply a Linux x86-64 QEMU `qemu-aarch64` executable and a separate test sysroot. This is optional developer verification; these external test binaries are not included in the APK or corresponding-source archive. `arm64_smoke_inputs.json` records the exact official download locations and verified hashes used for the 27 November 2026 test. The script itself performs no downloads.

The tested sysroot was assembled from the genuine Android 13 runtime APEX: unzip `apex_payload.img`, then extract its ext4 files with `debugfs -R 'rdump / /absolute/test-sysroot/apex/com.android.runtime' apex_payload.img`. Create `system/bin/linker64` as a relative symlink to `../../apex/com.android.runtime/bin/linker64`. Add the real AOSP implementation `liblog.so` and VNDK v33 `libc++.so` from the recorded URLs to `system/lib64`. Do not substitute the NDK link-time stub libraries. A local `debugfs` may emit ownership-restoration warnings when extracting as an unprivileged user; the test requires readable runtime contents, not root ownership.

```bash
python3 tools/thor/arm64_smoke.py \
  --apk dist/Thor-GTAV-Native-0.5.0-thor3.apk \
  --ndk "$ANDROID_NDK_HOME" \
  --qemu /absolute/path/to/qemu-aarch64 \
  --sysroot /absolute/path/to/test-sysroot \
  --out /absolute/path/to/separate-smoke-output
```

The JSON result binds every step to the APK and runtime input hashes and records command lines, exit codes and output. Bionic emits a warning that this userspace harness lacks `/linkerconfig/ld.config.txt`; the warning is preserved. This execution does **not** test an installed Android application's linker namespaces or SELinux rules, the Activity/service lifecycle, Vulkan, a graphics driver, GTA V, or Thor performance. The installer JNI symbol is looked up; its full game-build operation is not invoked by this smoke test. A physical device remains necessary for those acceptance checks.

Do not distribute a device's generated game library, installed game data, translated game shaders, disc images or title update.

## Render the actual Android menu Views on a developer host

`tests/android/ThorUiRenderTest.java` exercises the real `ThorActivity`, `SettingsActivity` and `StorageActivity` classes. `run_ui_render.py` compiles the unchanged app/SDL Java files and real Android resources, then runs them in **Robolectric 4.18 native graphics mode on API 35**. This produces host renders, not device screenshots. It checks the ownership gate, disabled Play before installation, controller RB category selection and controller A opening a value picker; the picker is cancelled. Storage inspection is read-only. No game installation or successful game evidence is fabricated.

For the focused A-button check, the harness first focuses the real View and then synchronizes `ShadowActivity.setCurrentFocus` to that same View. Robolectric's Activity shadow stores focus separately and otherwise returns null even when the View reports itself focused; the preserved investigation trace records that host limitation. Application input code is unchanged. This check does not claim physical controller delivery or Android window-manager behavior.

The harness saves ownership, Home and Graphics at 960×540 and 800×360 dp/pixels (mdpi, font scale 1), plus Presets and Storage at 960×540. It renders Android Views into an Android Bitmap/Canvas using Robolectric's native graphics library. PNGs, view trees, source/resource/dependency hashes and the exact command transcript are kept under `build/thor/ui-render`. Native library loading remains unavailable in this x86-64 harness, so Home can display that real host limitation; it is not an Android-device failure report.

Obtain the external developer dependencies separately; they are not included in the APK or source archive. With Maven installed, use the pinned test POM to resolve the test libraries into a separate directory:

```bash
mvn -f tests/android/robolectric-pom.xml \
  org.apache.maven.plugins:maven-dependency-plugin:3.8.1:copy-dependencies \
  -DincludeScope=test -DoutputDirectory=/absolute/path/to/robolectric-tools/lib
```

The API 35 runtime version is `android-all-instrumented-15-robolectric-14663667-2-i7.jar`; its official Maven Central URL and verified SHA-256/SHA-512 values are in `tests/android/robolectric-sdk-provenance.json`. Obtain that file into `/absolute/path/to/robolectric-tools/runtime/` and copy the provenance JSON there as `sdk-provenance.json`. The run script verifies the runtime hash, extracts the AndroidX AAR Java classes when needed, and executes entirely offline:

```bash
python3 tools/thor/run_ui_render.py \
  --sdk "$ANDROID_SDK_ROOT" \
  --robolectric /absolute/path/to/robolectric-tools
```

The helper uses the real JDK compiler module, so Java 21 with `jdk.compiler` is sufficient even without a `javac` launcher. Official Robolectric documentation: <https://robolectric.org/getting-started/>, <https://robolectric.org/simulator/>. Host rendering does not validate an installed APK's Android services, Vulkan, controller hardware, ARM64 native libraries or gameplay, and its output can differ from a device. The separate native ImGui menu preview/test is documented in `docs/THOR3_NATIVE_UI.md`.
