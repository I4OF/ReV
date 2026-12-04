// SPDX-License-Identifier: GPL-3.0-or-later
// Rootless, app-local Turnip loading. No network, global driver install or system-file changes.
#include "android_gpu_driver.h"

#include <adrenotools/driver.h>
#include <android/log.h>
#include <jni.h>
#include <dlfcn.h>
#include <elf.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {
std::mutex mutex;
std::string files_dir, hook_dir, package_id, library_name, state_dir, status, active_details;
void* loader = nullptr;
PFN_vkGetInstanceProcAddr dispatch = nullptr;
bool configured = false, initialized = false;
std::atomic<bool> custom_active{false};
std::atomic<unsigned> presented{0};

void Log(const std::string& text) {
  __android_log_print(ANDROID_LOG_INFO, "ThorGpuDriver", "%s", text.c_str());
}

std::string JString(JNIEnv* env, jstring s) {
  if (!s) return {};
  const char* chars = env->GetStringUTFChars(s, nullptr);
  if (!chars) return {};
  std::string text(chars);
  env->ReleaseStringUTFChars(s, chars);
  return text;
}

bool WriteState(const std::string& name, const std::string& text) {
  if (state_dir.empty()) return false;
  const auto target = state_dir + "/" + name;
  const auto temporary = target + ".tmp";
  int fd = open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (fd < 0) return false;
  size_t offset = 0;
  while (offset < text.size()) {
    ssize_t n = write(fd, text.data() + offset, text.size() - offset);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) { close(fd); unlink(temporary.c_str()); return false; }
    offset += static_cast<size_t>(n);
  }
  bool ok = fsync(fd) == 0;
  close(fd);
  if (!ok || rename(temporary.c_str(), target.c_str()) != 0) {
    unlink(temporary.c_str());
    return false;
  }
  return true;
}

void Status(const std::string& text) {
  status = text;
  Log(text);
  WriteState("last-launch.txt", text + "\n");
}

bool SafeId(const std::string& id) {
  return id.size() == 64 && std::all_of(id.begin(), id.end(), [](unsigned char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
  });
}

bool SafeLibrary(const std::string& name) {
  if (name.size() < 4 || name.size() > 160 || name.substr(name.size() - 3) != ".so") return false;
  if (name[0] == '.' || name.find("..") != std::string::npos) return false;
  return std::all_of(name.begin(), name.end(), [](unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
        || c == '_' || c == '-' || c == '.' || c == '+';
  });
}

bool PrivateDirectory(const std::string& path) {
  struct stat st{};
  return lstat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == getuid()
      // Android itself creates Context.getFilesDir() with mode 0771. Its app-UID group is
      // still private; our gpu_drivers subtree is additionally created with mode 0700.
      && !(st.st_mode & S_IWOTH) && (!(st.st_mode & S_IWGRP) || st.st_gid == getgid());
}

bool ElfLibrary(const std::string& path) {
  int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
  if (fd < 0) return false;
  struct stat st{};
  Elf64_Ehdr elf{};
  bool ok = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == getuid()
      && !(st.st_mode & (S_IWGRP | S_IWOTH)) && st.st_size >= static_cast<off_t>(sizeof(elf))
      && st.st_size <= (192LL << 20) && pread(fd, &elf, sizeof(elf), 0) == sizeof(elf)
      && std::memcmp(elf.e_ident, ELFMAG, SELFMAG) == 0
      && elf.e_ident[EI_CLASS] == ELFCLASS64 && elf.e_ident[EI_DATA] == ELFDATA2LSB
      && elf.e_ident[EI_VERSION] == EV_CURRENT && elf.e_type == ET_DYN
      && elf.e_machine == EM_AARCH64 && elf.e_version == EV_CURRENT;
  close(fd);
  return ok;
}

template<class T> T Function(PFN_vkGetInstanceProcAddr get, VkInstance instance, const char* name) {
  return reinterpret_cast<T>(get(instance, name));
}

// Test the same instance API level/surface extensions Plume needs before handing it a loader.
// This establishes initialization compatibility, not compatibility with every game's shader.
bool Probe(PFN_vkGetInstanceProcAddr get, bool require_turnip, std::string& details) {
  if (!get) { details = "no vkGetInstanceProcAddr"; return false; }
  auto create = Function<PFN_vkCreateInstance>(get, VK_NULL_HANDLE, "vkCreateInstance");
  auto extensions = Function<PFN_vkEnumerateInstanceExtensionProperties>(get, VK_NULL_HANDLE,
      "vkEnumerateInstanceExtensionProperties");
  auto version = Function<PFN_vkEnumerateInstanceVersion>(get, VK_NULL_HANDLE, "vkEnumerateInstanceVersion");
  uint32_t api = VK_API_VERSION_1_0;
  if (!create || !extensions || !version || version(&api) != VK_SUCCESS || api < VK_API_VERSION_1_2) {
    details = "Vulkan 1.2 loader unavailable"; return false;
  }
  uint32_t count = 0;
  if (extensions(nullptr, &count, nullptr) != VK_SUCCESS || count > 4096) {
    details = "instance-extension query failed"; return false;
  }
  std::vector<VkExtensionProperties> available(count);
  if (extensions(nullptr, &count, available.data()) != VK_SUCCESS) {
    details = "instance-extension enumeration failed"; return false;
  }
  const char* required[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME};
  for (const char* name : required) {
    if (std::none_of(available.begin(), available.end(), [name](const auto& e) {
      return std::strcmp(e.extensionName, name) == 0;
    })) { details = std::string("missing ") + name; return false; }
  }
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.pApplicationName = "Thor driver compatibility check";
  app.apiVersion = VK_API_VERSION_1_2;
  VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  info.pApplicationInfo = &app;
  info.enabledExtensionCount = 2;
  info.ppEnabledExtensionNames = required;
  VkInstance instance = VK_NULL_HANDLE;
  VkResult rc = create(&info, nullptr, &instance);
  if (rc != VK_SUCCESS || !instance) {
    details = "vkCreateInstance failed (" + std::to_string(rc) + ")"; return false;
  }
  auto destroy = Function<PFN_vkDestroyInstance>(get, instance, "vkDestroyInstance");
  auto enumerate = Function<PFN_vkEnumeratePhysicalDevices>(get, instance, "vkEnumeratePhysicalDevices");
  auto properties = Function<PFN_vkGetPhysicalDeviceProperties2>(get, instance, "vkGetPhysicalDeviceProperties2");
  auto queues = Function<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(get, instance, "vkGetPhysicalDeviceQueueFamilyProperties");
  auto device_extensions = Function<PFN_vkEnumerateDeviceExtensionProperties>(get, instance, "vkEnumerateDeviceExtensionProperties");
  auto create_device = Function<PFN_vkCreateDevice>(get, instance, "vkCreateDevice");
  auto get_device_proc = Function<PFN_vkGetDeviceProcAddr>(get, instance, "vkGetDeviceProcAddr");
  bool valid = false;
  details = "no compatible graphics device";
  if (destroy && enumerate && properties && queues && device_extensions && create_device && get_device_proc) {
    count = 0;
    if (enumerate(instance, &count, nullptr) == VK_SUCCESS && count > 0 && count <= 64) {
      std::vector<VkPhysicalDevice> devices(count);
      if (enumerate(instance, &count, devices.data()) == VK_SUCCESS) {
        for (VkPhysicalDevice physical : devices) {
          VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
          VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
          props.pNext = &driver;
          properties(physical, &props);
          if (props.properties.apiVersion < VK_API_VERSION_1_2) continue;
          if (require_turnip && (props.properties.vendorID != 0x5143
              || driver.driverID != VK_DRIVER_ID_MESA_TURNIP)) {
            details = "selected Turnip did not become the active driver; observed "
                + std::string(driver.driverName) + " / " + props.properties.deviceName;
            continue;
          }
          uint32_t queue_count = 0;
          queues(physical, &queue_count, nullptr);
          if (queue_count == 0 || queue_count > 1024) continue;
          std::vector<VkQueueFamilyProperties> families(queue_count);
          queues(physical, &queue_count, families.data());
          uint32_t family = queue_count;
          for (uint32_t i = 0; i < queue_count; ++i)
            if (families[i].queueCount && (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)) { family = i; break; }
          if (family == queue_count) continue;
          uint32_t extension_count = 0;
          if (device_extensions(physical, nullptr, &extension_count, nullptr) != VK_SUCCESS
              || extension_count > 4096) continue;
          std::vector<VkExtensionProperties> device_ext(extension_count);
          if (device_extensions(physical, nullptr, &extension_count, device_ext.data()) != VK_SUCCESS) continue;
          if (std::none_of(device_ext.begin(), device_ext.end(), [](const auto& e) {
            return std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0;
          })) continue;
          float priority = 1.0f;
          VkDeviceQueueCreateInfo queue{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
          queue.queueFamilyIndex = family; queue.queueCount = 1; queue.pQueuePriorities = &priority;
          VkDeviceCreateInfo device_info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
          device_info.queueCreateInfoCount = 1; device_info.pQueueCreateInfos = &queue;
          const char* swapchain = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
          device_info.enabledExtensionCount = 1; device_info.ppEnabledExtensionNames = &swapchain;
          VkDevice device = VK_NULL_HANDLE;
          rc = create_device(physical, &device_info, nullptr, &device);
          if (rc != VK_SUCCESS || !device) continue;
          auto destroy_device = reinterpret_cast<PFN_vkDestroyDevice>(get_device_proc(device, "vkDestroyDevice"));
          if (!destroy_device) continue;
          destroy_device(device, nullptr);
          details = std::string(driver.driverName) + " / " + props.properties.deviceName
              + " / Vulkan " + std::to_string(VK_API_VERSION_MAJOR(props.properties.apiVersion))
              + "." + std::to_string(VK_API_VERSION_MINOR(props.properties.apiVersion));
          valid = true;
          break;
        }
      }
    }
  }
  if (destroy) destroy(instance, nullptr);
  return valid;
}

PFN_vkGetInstanceProcAddr InitializeLocked() {
  if (initialized) return dispatch;
  initialized = true;
  std::string reason;
  const std::string marker = state_dir.empty() ? std::string() : state_dir + "/starting";
  if (!marker.empty() && access(marker.c_str(), F_OK) == 0) {
    reason = "Previous custom-driver startup did not finish; system fallback. ";
    package_id.clear();
    unlink(marker.c_str());
  }
  if (!package_id.empty()) {
    const std::string directory = state_dir + "/packages/" + package_id;
    bool validated = SafeId(package_id) && SafeLibrary(library_name)
        && PrivateDirectory(files_dir) && PrivateDirectory(state_dir)
        && PrivateDirectory(state_dir + "/packages") && PrivateDirectory(directory)
        && ElfLibrary(directory + "/" + library_name);
    if (!validated) {
      reason = "Custom driver failed private-path/ELF validation; system fallback. ";
    } else if (access("/dev/kgsl-3d0", F_OK) != 0) {
      reason = "An Adreno KGSL device was not found; system fallback. ";
    } else if (!WriteState("starting", package_id + "\n")) {
      reason = "Could not create driver recovery marker; system fallback. ";
    } else {
      // Adrenotools requires a trailing slash for its driver-directory concatenation.
      void* candidate = adrenotools_open_libvulkan(RTLD_NOW | RTLD_LOCAL, ADRENOTOOLS_DRIVER_CUSTOM,
          nullptr, hook_dir.c_str(), (directory + "/").c_str(), library_name.c_str(), nullptr, nullptr);
      auto get = candidate ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(candidate, "vkGetInstanceProcAddr")) : nullptr;
      std::string details;
      if (Probe(get, true, details)) {
        loader = candidate; dispatch = get; custom_active.store(true); active_details = details;
        Status("Custom Turnip active: " + details + ". Startup recovery guard is armed.");
        return dispatch;
      }
      // Do not unload a Vulkan implementation after it has run: driver TLS/background workers
      // can outlive a failed probe. It stays loaded but is never handed to the game renderer.
      reason = "Custom driver initialization rejected (" + details + "); system fallback. ";
      unlink(marker.c_str());
    }
  }
  loader = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
  dispatch = loader ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(loader, "vkGetInstanceProcAddr")) : nullptr;
  std::string details;
  if (!Probe(dispatch, false, details)) {
    dispatch = nullptr;
    Status(reason + "System Vulkan initialization failed: " + details);
  } else {
    Status(reason + "System driver active: " + details);
  }
  return dispatch;
}
} // namespace

extern "C" __attribute__((visibility("default"))) PFN_vkGetInstanceProcAddr
gtav_android_vulkan_get_instance_proc_addr() {
  std::lock_guard<std::mutex> lock(mutex);
  return InitializeLocked();
}

extern "C" __attribute__((visibility("default"))) void gtav_android_driver_presented() {
  if (!custom_active.load() || presented.fetch_add(1) != 299) return;
  std::lock_guard<std::mutex> lock(mutex);
  unlink((state_dir + "/starting").c_str());
  Status("Custom Turnip active: " + active_details + ". Startup guard cleared after 300 presented frames.");
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_gtavrecomp_app_GpuDriverManager_nativeConfigure(JNIEnv* env, jclass,
    jstring files, jstring hooks, jstring id, jstring name) {
  std::lock_guard<std::mutex> lock(mutex);
  if (configured || initialized) {
    return env->NewStringUTF((status + " Driver changes apply after a fresh game process.").c_str());
  }
  files_dir = JString(env, files);
  hook_dir = JString(env, hooks);
  package_id = JString(env, id);
  library_name = JString(env, name);
  state_dir = files_dir + "/gpu_drivers";
  configured = true;
  InitializeLocked();
  return env->NewStringUTF(status.c_str());
}
