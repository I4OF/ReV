# Native Android launch audit and fixes

Audit date: 2026-11-27. Base: the source archive and Android release for upstream
`v0.5.0-android`, tag revision `0b0850623c7f24cefd6081a18d1df3996ee167cf`.
This document describes source changes and host verification. No AYN Thor, Android
GPU, Xbox disc images, generated title library, or playable GTA V scene was available
for an end-to-end hardware test.

## Concrete presentation fix

The native renderer requests five swapchain images on Android. Its frame pipeline
can retain images while the submission thread presents earlier frames. Upstream
Plume changed `maxImageCount == 0` into `minImageCount`, then clamped the request to
that value. For example, `(requested=5, minimum=3, maximum=0)` incorrectly became 3.
Vulkan defines a zero maximum as **no upper limit**. The resulting reduction in image
count can exhaust the acquisition allowance while images are in flight.

`thirdparty/plume/plume_swapchain_policy.h` now preserves the requested count when
the maximum is zero, raises requests below the minimum, and applies a finite upper
limit when one exists. The constructor and resize path both use this policy.
The original requested count is retained separately from the actual returned image
count so a later resize negotiates correctly again.

This fixes a source defect and a testable configuration case. It does **not** prove
that a particular Thor firmware reports a zero maximum or that a hardware stall
was reproduced in this workspace. The Vulkan capability values and actual device
results still need to be collected on the device.

Primary contract: [VkSurfaceCapabilitiesKHR](https://docs.vulkan.org/refpages/latest/refpages/source/VkSurfaceCapabilitiesKHR.html).

## Surface recovery and renderer initialization

Plume previously returned an allocated swapchain wrapper even when native surface
creation or format selection had failed. Its `resize()` could then use an absent
surface or undefined format. The wrapper now records successful initialization;
resize fails safely until the wrapper is recreated. Android native-window absence
is handled without passing a null window to Vulkan. Surface-capability, format,
and presentation-mode query failures retain their actual `VkResult` in stderr.

The renderer now checks the result of main-thread window setup and initial resize.
An Android surface that is temporarily absent or not ready goes through the existing
surface recreation path. This preserves background/foreground behavior. It does
not invent a replacement surface or report a frame while no image was presented.

Previously, `backend_.Init()` failure still returned success and the renderer
displayed only a clear color. Backend initialization failure now writes a durable
failure status and requests the SDK's ordinary SDL quit path. Other renderer
initialization failures and C++ exceptions take that path too. Producer and guest
swap waiters are notified so they do not repeatedly wait for a renderer that stopped.
The SDK can hard-exit with status zero while closing; the failure file is flushed
before the quit event is queued and is not overwritten by a nominal return.

There is no silent switch to a different rendering engine. The existing custom-driver
probe can select the system driver when custom-driver probing fails. If a driver
passes that probe but later fails to create the full rendering backend, the launcher
receives the error and the user can select the system driver for the next process.
Changing Vulkan dispatchers after renderer resources exist would not be a safe
fallback.

## Native loader and ABI review

The supported release topology remains:

1. SDL loads APK-installed `libmain.so`.
2. The bootstrap opens `getFilesDir()/libgtav_game.so` using
   `dlopen(RTLD_NOW | RTLD_LOCAL)`.
3. The generated game library has the APK's `libgtav_fast.so` in its dependency tree.
   Bionic resolves host hooks and the generated game's intentionally unresolved
   calls within that load group.
4. The bootstrap resolves the native host's `SDL_main` through the game handle and
   calls it. The resource-report JNI wrapper also resolves its host function through
   that handle.

The bootstrap now rejects a missing or recursive main entry and records the exact
loader error and resolved entry library. It records the returned native exit code,
including negative values, and catches C++ exceptions crossing the entry boundary.
It does not close a game-library handle while native workers might still use it.

Inspection of the authenticated upstream and recovered previous fork ELF libraries
did not establish an `RTLD_LOCAL` bug. The SDK's four `rex_skip_rendering_*`
`dlsym(RTLD_DEFAULT, ...)` lookup strings are in `librexgpu-xenos.so`; that plugin is
a dependency of `libgtav_fast.so` and belongs to the generated game's load group.
They are not in the earlier-loaded `librexruntime.so`. Changing all libraries to
`RTLD_GLOBAL` without evidence would change symbol interposition unnecessarily.

The APK host must continue to ship the exact matching generated import/export
interface and SDK headers. Static ELF closure and export checks can establish
packaging consistency; they cannot establish that an unseen title's generated
code or guest behavior is correct.

## Android and Vulkan requirements found in the actual source

Executable build tools belong in the APK-installed `nativeLibraryDir`, with native
library extraction enabled. Android 10's target-29 rule blocks `execve` from a
writable app home. A generated PIC native library loaded with `dlopen` is a
different operation. The Android 14 read-only dynamic-code compatibility change is
named `ENFORCE_READ_ONLY_JAVA_DCL`; it is not evidence that target 34 prohibits this
native library layout. The installer separately validates and publishes its output.

This host's Plume instance and the existing driver probe request Vulkan **1.2**.
The probe also checks Android surface support, a graphics queue, and the swapchain
extension, then creates a test logical device. Passing that probe is not proof that
the game's full descriptor, shader, memory, and pipeline workload is supported.
The upstream release page's general Vulkan 1.1 description does not change the
requirements of this pinned code. No blind API-version downgrade was added.

Primary references:

- [Upstream Android release](https://github.com/andrewnakas/gtav-recomp/releases/tag/v0.5.0-android).
- [Android 10 behavior changes](https://developer.android.com/about/versions/10/behavior-changes-10).
- [Android 14 compatibility framework changes](https://developer.android.com/about/versions/14/reference/compat-framework-changes).
- [Bionic linker changes for NDK developers](https://android.googlesource.com/platform/bionic/+/master/android-changes-for-ndk-developers.md).

## Durable launch diagnostics

`GameActivity` supplies `GTAV_BOOT_LOG=<private files>/native-launch.log` and a fresh
`GTAV_SESSION_ID`. The bootstrap and host share a small header implementation rather
than adding a circular library dependency.

| File | Contents and bounds |
| --- | --- |
| `native-launch.log` | Startup stage and exact failure records; at most 128 KiB; created with mode 0600; flushed after each record. |
| `native-launch.log.status` | Atomically replaced Java Properties record, flushed before rename. Fields: `version`, `session`, `state`, `message`, `when` in epoch milliseconds, and `exit_code` for returns/errors. |

States are `starting`, `loaded`, `running`, `failed`, and `returned`. **`running`
means entry into native host main, not gameplay.** Renderer, XEX loading, and guest
entry-thread milestones are diagnostic notes only. A `failed` state is sticky within
the same session. A new nonce can start a new status record. Java accepts a native
status only for its current launch nonce.

Separate file descriptors use a file lock to coordinate writers across the two
DSOs. Atomic status replacement prevents Java from observing a partially written
record. Properties values escape newlines and Unicode correctly. Symbolic-link
log paths are not followed. Diagnostic failures do not throw into the game entry.

These files are included by the launcher's local diagnostics exporter. Device
process-exit records, when available, are additional observations for abrupt crashes;
the boot status writer is not a signal handler and cannot recover an arbitrary
native crash or Android process termination.

## Verification

Both regression programs compile with host C++20, `-Wall -Wextra -Werror`, and pass:

```sh
g++ -std=c++20 -O2 -Wall -Wextra -Werror tests/thor_swapchain_policy_test.cpp -o /tmp/thor_swapchain_policy_test
/tmp/thor_swapchain_policy_test
g++ -std=c++20 -O2 -Wall -Wextra -Werror -pthread tests/thor_boot_log_test.cpp -o /tmp/thor_boot_log_test
/tmp/thor_boot_log_test
```

The swapchain regression covers the zero-maximum bug, finite maximum limits,
requests below the minimum, and valid capability combinations. The bootstrap test
checks session binding, failure preservation after zero return, concurrent writers,
negative exit codes, atomic status publication, Unicode/newline properties encoding,
bounded log size, permissions, and rejected symlink paths.

The exact host transcript is recorded during the build under
`verification/native-launch-host-tests.txt` and merged into the distributed test
results. ARM64 cross-compilation, final ELF import/export closure, package contents,
and signing are separate release checks recorded by the build workflow. No results
in this document establish actual game loading, controller pause behavior, visual
correctness, performance, temperature, or memory usage on the AYN Thor.
