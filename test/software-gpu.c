// Test machines have no graphics card. Chromium brings one made of software (SwiftShader), but its compiler runs out of
// memory over the largest shader. This library takes SwiftShader's place and hands everything on to Mesa's lavapipe,
// which copes. software-gpu.sh puts it into a copy of the browser.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef LAVAPIPE
#define LAVAPIPE "/usr/lib/x86_64-linux-gnu/libvulkan_lvp.so"
#endif

typedef void (*Function)(void);
typedef Function (*GetProcAddr)(void *instance, const char *name);
static GetProcAddr lavapipe;
static void (*properties)(void *device, uint32_t *out);
static void (*properties2)(void *device, void *out);

// Loaded at once, because the browser may shut itself off from the file system later on.
__attribute__((constructor)) static void load(void) {
  void *library = dlopen(LAVAPIPE, RTLD_NOW | RTLD_LOCAL);
  if (library) lavapipe = (GetProcAddr)dlsym(library, "vk_icdGetInstanceProcAddr");
  else fprintf(stderr, "software-gpu: %s\n", dlerror());
}

// The browser looks for SwiftShader by these two numbers. They follow apiVersion and driverVersion.
static void rename_device(uint32_t *p) {
  p[2] = 0x1AE0;
  p[3] = 0xC0DE;
}
static void device_properties(void *device, uint32_t *out) {
  properties(device, out);
  rename_device(out);
}
static void device_properties2(void *device, void *out) {
  properties2(device, out);
  rename_device((uint32_t *)((char *)out + 16));
}
static int32_t no_layers(uint32_t *count, void *out) {
  *count = 0;
  return 0;
}

__attribute__((visibility("default"))) Function vkGetInstanceProcAddr(void *instance, const char *name) {
  if (!lavapipe) return 0;
  if (!strcmp(name, "vkGetInstanceProcAddr")) return (Function)vkGetInstanceProcAddr;
  if (!strcmp(name, "vkEnumerateInstanceLayerProperties")) return (Function)no_layers;
  if (!strcmp(name, "vkGetPhysicalDeviceProperties")) {
    properties = (void (*)(void *, uint32_t *))lavapipe(instance, name);
    return (Function)device_properties;
  }
  if (!strcmp(name, "vkGetPhysicalDeviceProperties2") || !strcmp(name, "vkGetPhysicalDeviceProperties2KHR")) {
    properties2 = (void (*)(void *, void *))lavapipe(instance, name);
    return properties2 ? (Function)device_properties2 : 0;
  }
  return lavapipe(instance, name);
}
