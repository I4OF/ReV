# Thor native Android build 0.5.0-thor2

Prepared 27 November 2026. This revision continues the native v0.5.0-android fork. It keeps the local disc/TU27 installer, on-device ARM64 game build and shader translation, ownership declaration, selected-document access, native settings, RB+B pause integration and offline driver importer.

## Changes that address installation and launch failures

- **Vulkan swapchain count:** a surface capability value of `maxImageCount == 0` means no specified maximum. Treating it as the minimum incorrectly reduced the renderer's requested image count. The renderer needs sufficient images for Android's presentation queue and frames in flight. The corrected selection respects finite bounds without treating zero as a small limit. The actual Thor surface values and any hardware hang remain unmeasured here.
- **Android linker concurrency:** the device's final LLD invocation uses `--threads=1`. This reduces parallel linking and its memory pressure. Upstream issue #48 reports an Android14 tagged-pointer abort at this stage; a separate LLVM issue documents a related parallel-linking failure and a single-worker mitigation. The cause of #48 has not been reproduced or proven fixed here, and no allocator error checks are bypassed by this change.
- **Link input durability:** the response file containing object inputs is committed atomically, checked before LLD starts, and quotes filenames correctly. A write failure or cancellation must not silently consume a partial/stale list or replace a prior completed library.
- **Import recovery:** copied disc data must match the expected size and hash before replacing an installed destination. A damaged source cannot overwrite a previously valid installed file and only report the mismatch afterwards.
- **Renderer initialization errors:** failed backend/surface initialization is propagated as a failed startup instead of reporting success and leaving a blank render surface with the guest still running. The renderer retains normal surface-recreation handling.
- **Native bootstrap evidence:** private local logs record validation, shared-library loading, host entry, initialization failure and return status. Entering the host does not constitute successful gameplay.
- **Launcher recovery:** a restored Activity checks its session before consuming a launch ticket, and a rejected Activity removes only its own pending ticket. The launcher refreshes when pending launches end, and native library errors are retained instead of leaving an unexplained failed launch. The ownership, completed-install and hash-verification gates remain in place.
- **Local diagnosis:** exported diagnostics include Java/native startup status and Android's retained process-exit records for this app. These records require no root, broad storage, network or developer access. An exit reason is shown as Android reported it, without guessing that every signal is a memory failure.

## Updating

The application ID is `dev.thor.gtav`, version code `5002`, signed with the same certificate as thor1. Installing over thor1 preserves the application's private data. Use **Install / Resume** once to verify existing data and rebuild the user's game library against this native runtime. Then use **Play**. The new APK does not contain that generated game library or any game assets.

Use the system driver for the initial attempt. If a trusted compatible Turnip ZIP is already on the device, it can be imported locally through the existing driver manager. Successful ZIP import is distinct from successful driver execution.

## Evidence and limits

The accompanying `verification/test-results.txt` and build JSON describe the exact completed checks and hashes for this revision. Synthetic linking, source compilation, package integrity, native symbol validation and emulated tool execution, when recorded, are separate from Android application installation and GTA V gameplay.

There is no connected Thor, supported Android application execution target or user game-media corpus in this environment. The full generated-game build, successful story/save launch, actual controller/pause behavior, native driver execution, visual correctness and extended FPS/memory/thermal results therefore remain device acceptance tests. No benchmark values are fabricated.

The profiles and unsupported controls remain as documented in `THOR_USER_GUIDE.md`. In particular, complete shadow/reflection removal, grass controls, draw distance, geometric LOD, selectable anti-aliasing and live adaptive resolution are not newly implemented by this revision. The 30–60 FPS, approximately 5 GB and 50–70°C goals remain unverified targets.

## Primary technical references

- Upstream release: https://github.com/andrewnakas/gtav-recomp/releases/tag/v0.5.0-android
- Current Android linking report: https://github.com/andrewnakas/gtav-recomp/issues/48
- LLVM parallel-linking report and workaround discussion: https://github.com/llvm/llvm-project/issues/62165
- Vulkan surface count definitions: https://docs.vulkan.org/refpages/latest/refpages/source/VkSurfaceCapabilitiesKHR.html
- Android own-process exit history: https://developer.android.com/reference/android/app/ActivityManager#getHistoricalProcessExitReasons(java.lang.String,%20int,%20int)
