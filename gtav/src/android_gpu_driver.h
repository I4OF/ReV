// SPDX-License-Identifier: GPL-3.0-or-later
// Android driver dispatch shared by Plume and the JNI setup module.
#pragma once

#ifdef __ANDROID__
#ifndef VK_USE_PLATFORM_ANDROID_KHR
#define VK_USE_PLATFORM_ANDROID_KHR 1
#endif
#include <vulkan/vulkan.h>

extern "C" {
// Initializes once. The returned dispatcher and its loader stay alive for the process lifetime.
__attribute__((visibility("default"))) PFN_vkGetInstanceProcAddr
gtav_android_vulkan_get_instance_proc_addr();
// Call only after a real successful present. Clears the custom-driver startup marker at frame 300.
__attribute__((visibility("default"))) void gtav_android_driver_presented();
}
#endif
