// gtav - libmain.so for the Android release layout (GTAV_GAME_DLL).
//
// The APK holds no game code. The player's install builds libgtav_game.so from their own discs
// into the app's internal files folder (external storage is mounted noexec). SDL's activity loads
// this library and calls SDL_main; it opens libgtav_game.so, whose dependency libgtav_fast.so (our
// code, in the APK) holds the real SDL_main. bionic resolves the undefined symbols of both
// libraries inside that one dlopen'd tree, so the game finds the hooks and the bridge in
// libgtav_fast.so and libgtav_fast.so finds the game functions it calls.

#include <SDL3/SDL.h>
#include <android/log.h>
#include <dlfcn.h>
#include <jni.h>

#include <atomic>
#include <cstdint>
#include <exception>
#include <string>

#include "native/thor_boot_log.h"

namespace {
using ResourceFn = void (*)(int, float, int64_t, int);
std::atomic<ResourceFn> g_resource_report{nullptr};

void Fail(const std::string& what) {
  gtav::native::thor_boot::Report("failed", what, 1);
  __android_log_print(ANDROID_LOG_ERROR, "gtav", "%s", what.c_str());
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "GTA V", what.c_str(), nullptr);
}

}  // namespace

extern "C" JNIEXPORT void JNICALL Java_com_gtavrecomp_app_GameActivity_nativeReportResources(
    JNIEnv*, jclass, jint status, jfloat headroom, jlong pss_kib, jboolean enabled) {
  // Java's sampler may run before dlopen finishes. The next sample is forwarded once ready;
  // no dlopen from a telemetry callback and no unresolved JNI dependency on libgtav_fast.so.
  if (auto report = g_resource_report.load())
    report(int(status), float(headroom), int64_t(pss_kib), enabled == JNI_TRUE ? 1 : 0);
}

extern "C" __attribute__((visibility("default"))) int SDL_main(int argc, char* argv[]) {
  using namespace gtav::native;
  thor_boot::Report("starting", "Android native bootstrap entered; loading the verified local game library.");
  const char* files = SDL_GetAndroidInternalStoragePath();
  if (!files) {
    Fail(std::string("No internal storage folder: ") + SDL_GetError());
    return 1;
  }
  std::string path = std::string(files) + "/libgtav_game.so";
  thor_boot::Note("dlopen RTLD_NOW | RTLD_LOCAL: " + path);
  void* game = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
  if (!game) {
    const char* err = dlerror();
    Fail("Android could not load the locally compiled game library. Return to Setup to verify or rebuild it. "
         "Export diagnostics to retain the loader's exact cause.\n\n" + path + ":\n" +
         (err ? err : "dlopen failed without additional error text"));
    return 1;
  }
  // dlsym on the handle searches its dependency tree: libgtav_game.so, then libgtav_fast.so.
  g_resource_report = reinterpret_cast<ResourceFn>(dlsym(game, "gtav_thor_report_resources"));
  using MainFn = int (*)(int, char**);
  auto real_main = reinterpret_cast<MainFn>(dlsym(game, "SDL_main"));
  if (!real_main || real_main == &SDL_main) {
    g_resource_report = nullptr;
    Fail("The installed game library does not resolve the native host's SDL_main entry point. "
         "Rebuild the game with this APK's matching offline kit.");
    return 1;
  }
  Dl_info main_info{};
  if (dladdr(reinterpret_cast<void*>(real_main), &main_info) && main_info.dli_fname)
    thor_boot::Note(std::string("Resolved native SDL_main in ") + main_info.dli_fname);
  thor_boot::Report("loaded", "The generated game library and its native host dependencies loaded.");
  thor_boot::Report("running", "Entering native host main. This is startup status, not gameplay evidence.");
  int result = 1;
  try {
    result = real_main(argc, argv);
    thor_boot::Report("returned", result == 0 ? "Native host main returned normally."
        : "Native host main returned an error. Export diagnostics and inspect logs/gtav.log and logs/stderr.txt.",
        result);
  } catch (const std::exception& e) {
    Fail(std::string("Native host startup raised an exception: ") + e.what());
  } catch (...) {
    Fail("Native host startup raised an unknown exception. Export local diagnostics to inspect the last startup stage.");
  }
  g_resource_report = nullptr;
  return result;
}
