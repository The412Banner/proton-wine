#if 0
#pragma makedep unix
#endif

#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "windef.h"
#include "winnt.h"
#include "winternl.h"
#include "wine/server_protocol.h"
#include "wine/vulkan_driver.h"

#include "openxr_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(openxr);

static BOOL should_silence_openxr_loader_errors(void)
{
  const char *value = getenv("PROTON_USE_EXTERNAL_VR");

  return !value || !value[0] || !strcmp(value, "0");
}

static int silence_openxr_loader_errors_begin(void)
{
  int saved_stderr, devnull;

  if (!should_silence_openxr_loader_errors())
    return -1;

  if ((saved_stderr = dup(STDERR_FILENO)) == -1)
    return -1;

  if ((devnull = open("/dev/null", O_WRONLY)) == -1)
  {
    close(saved_stderr);
    return -1;
  }

  if (dup2(devnull, STDERR_FILENO) == -1)
  {
    close(devnull);
    close(saved_stderr);
    return -1;
  }

  close(devnull);
  return saved_stderr;
}

static void silence_openxr_loader_errors_end(int saved_stderr)
{
  if (saved_stderr == -1)
    return;

  dup2(saved_stderr, STDERR_FILENO);
  close(saved_stderr);
}

static struct {
  const char *win32_ext, *linux_ext;
  BOOL remove_original;
  BOOL force_enable;
} substitute_extensions[] = {
    {"XR_KHR_D3D11_enable", "XR_KHR_vulkan_enable"},
    {"XR_KHR_D3D12_enable", "XR_KHR_vulkan_enable"},
    {"XR_KHR_win32_convert_performance_counter_time", "XR_KHR_convert_timespec_time", TRUE, TRUE},
};

static XrResult (*p_xrConvertTimespecTimeToTimeKHR)(XrInstance, const struct timespec *, XrTime *);
static XrResult (*p_xrConvertTimeToTimespecTimeKHR)(XrInstance, XrTime, struct timespec *);

struct openxr_instance_funcs g_xr_host_instance_dispatch_table;

static pthread_mutex_t session_list_mutex = PTHREAD_MUTEX_INITIALIZER;
struct host_client_mapping
{
  struct list entry;
  uint64_t host;
  uint64_t client;
};
static struct list session_list = LIST_INIT(session_list);

static uint64_t xr_wrap_handle(uint64_t host)
{
  struct host_client_mapping *m;
  uint64_t ret = 0;

  pthread_mutex_lock(&session_list_mutex);
  LIST_FOR_EACH_ENTRY(m, &session_list, struct host_client_mapping, entry)
  {
    if (m->host == host)
    {
      ret = m->client;
      break;
    }
  }
  pthread_mutex_unlock(&session_list_mutex);
  if (!ret)
    ERR("host handle 0x%s not found.\n", wine_dbgstr_longlong(host));
  return ret;
}

XrSession xr_wrap_host_session(XrSession host)
{
  return (XrSession)(uintptr_t)xr_wrap_handle((uintptr_t)host);
}

static void xr_add_client_host_mapping(uint64_t client, uint64_t host)
{
  struct host_client_mapping *m = calloc(1, sizeof(*m));

  m->client = client;
  m->host = host;
  pthread_mutex_lock(&session_list_mutex);
  list_add_head(&session_list, &m->entry);
  pthread_mutex_unlock(&session_list_mutex);
}

static void xr_remove_client_host_mapping(uint64_t host)
{
  struct host_client_mapping *m;
  BOOL found = FALSE;

  pthread_mutex_lock(&session_list_mutex);
  LIST_FOR_EACH_ENTRY(m, &session_list, struct host_client_mapping, entry)
  {
    if (m->host == host)
    {
      list_remove(&m->entry);
      free(m);
      found = TRUE;
      break;
    }
  }
  pthread_mutex_unlock(&session_list_mutex);
  if (!found)
    ERR("host handle 0x%s not found.\n", wine_dbgstr_longlong(host));
}

XrResult WINAPI wine_xrCreateInstance(const XrInstanceCreateInfo *createInfo, XrInstance *instance) {
  XrResult res;
  uint32_t i, j, count = 0;
  XrInstanceCreateInfo our_createInfo;
  const char *ext_name;
  const char **new_list;
  int saved_stderr;

  TRACE("%p, %p\n", createInfo, instance);

  TRACE("Incoming extensions:\n");
  for (i = 0; i < createInfo->enabledExtensionCount; ++i) {
    TRACE("  -%s\n", createInfo->enabledExtensionNames[i]);
  }

  new_list = malloc(createInfo->enabledExtensionCount * sizeof(*new_list));

  /* remove win32 extensions */
  for (i = 0; i < createInfo->enabledExtensionCount; ++i) {
    ext_name = createInfo->enabledExtensionNames[i];
    for (j = 0; j < ARRAY_SIZE(substitute_extensions); ++j) {
      if (!strcmp(ext_name, substitute_extensions[j].win32_ext)) {
        if (substitute_extensions[j].force_enable) {
          ext_name = NULL;
        } else {
          ext_name = substitute_extensions[j].linux_ext;
        }
        break;
      }
    }
    if (ext_name) {
      new_list[count++] = ext_name;
    }
  }

  our_createInfo = *createInfo;
  our_createInfo.enabledExtensionNames = (const char *const *)new_list;
  our_createInfo.enabledExtensionCount = count;
  createInfo = &our_createInfo;

  TRACE("Enabled extensions:\n");
  for (i = 0; i < createInfo->enabledExtensionCount; ++i) {
    TRACE("  -%s\n", createInfo->enabledExtensionNames[i]);
  }

  saved_stderr = silence_openxr_loader_errors_begin();
  res = xrCreateInstance(createInfo, instance);
  silence_openxr_loader_errors_end(saved_stderr);
  if (res != XR_SUCCESS) {
    WARN("xrCreateInstance failed: %d\n", res);
    goto cleanup;
  }

#define USE_XR_FUNC(x) \
  xrGetInstanceProcAddr(*instance, #x, (PFN_xrVoidFunction *)&g_xr_host_instance_dispatch_table.p_##x);
  ALL_XR_INSTANCE_FUNCS()
#undef USE_XR_FUNC

  /* These will be NULL if XR_KHR_convert_timespec_time is not available. */
  xrGetInstanceProcAddr(*instance, "xrConvertTimespecTimeToTimeKHR",
                        (PFN_xrVoidFunction *)&p_xrConvertTimespecTimeToTimeKHR);
  xrGetInstanceProcAddr(*instance, "xrConvertTimeToTimespecTimeKHR",
                        (PFN_xrVoidFunction *)&p_xrConvertTimeToTimespecTimeKHR);

cleanup:
  free((void *)our_createInfo.enabledExtensionNames);
  return res;
}

XrResult WINAPI wine_xrCreateSession(XrInstance instance, const XrSessionCreateInfo *createInfo, XrSession *session) {
  wine_XrInstance *wine_instance = wine_instance_from_handle(instance);
  wine_XrSession *wine_session = *(wine_XrSession **)session;
  XrResult res;
  XrSessionCreateInfo our_create_info;
  XrGraphicsBindingVulkanKHR our_vk_binding;

  if (createInfo->next) {
    switch (((XrBaseInStructure *)createInfo->next)->type) {
      case XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR /* == XR_TYPE_GRAPHICS_BINDING_VULKAN_KHR */: {
        const XrGraphicsBindingVulkanKHR *their_vk_binding = (const XrGraphicsBindingVulkanKHR *)createInfo->next;

        our_vk_binding = *their_vk_binding;
        our_vk_binding.instance = vulkan_instance_from_handle(their_vk_binding->instance)->host.instance;
        our_vk_binding.physicalDevice = vulkan_physical_device_from_handle(their_vk_binding->physicalDevice)->host.physical_device;
        our_vk_binding.device = vulkan_device_from_handle(their_vk_binding->device)->host.device;

        our_create_info = *createInfo;
        our_create_info.next = &our_vk_binding;
        createInfo = &our_create_info;
        break;
      }
      default:
        ERR("Unhandled graphics binding type: %d\n", ((XrBaseInStructure *)createInfo->next)->type);
        break;
    }
  }

  wine_session->client_session = (XrSession)(uintptr_t)wine_session;
  res = g_xr_host_instance_dispatch_table.p_xrCreateSession(wine_instance->host_instance, createInfo, &wine_session->host_session);
  if (res != XR_SUCCESS) {
    WARN("xrCreateSession failed: %d\n", res);
    return res;
  }
  xr_add_client_host_mapping((uintptr_t)wine_session->client_session, (uintptr_t)wine_session->host_session);
  return XR_SUCCESS;
}

XrResult wine_xrDestroySession(XrSession session)
{
  XrSession host_session = wine_session_from_handle(session)->host_session;
  XrResult ret;

  ret = g_xr_host_instance_dispatch_table.p_xrDestroySession(host_session);
  if (ret != XR_SUCCESS) return ret;
  xr_remove_client_host_mapping((uintptr_t)host_session);
  return ret;
}

XrResult WINAPI wine_xrCreateSwapchain(XrSession session,
                                       const XrSwapchainCreateInfo *createInfo,
                                       XrSwapchain *swapchain) {
  return g_xr_host_instance_dispatch_table.p_xrCreateSwapchain(wine_session_from_handle(session)->host_session,
                                                               createInfo, swapchain);
}

XrResult WINAPI wine_xrCreateAppConsumedSwapchainEXT(XrSession session,
                                       const XrAppConsumedSwapchainCreateInfoEXT *createInfo,
                                       XrAppConsumedSwapchainEXT *swapchain) {
  return g_xr_host_instance_dispatch_table.p_xrCreateAppConsumedSwapchainEXT(wine_session_from_handle(session)->host_session,
                                                               createInfo, swapchain);
}

XrResult WINAPI wine_xrEnumerateInstanceExtensionProperties(const char *layerName,
                                                            uint32_t propertyCapacityInput,
                                                            uint32_t *propertyCountOutput,
                                                            XrExtensionProperties *properties) {
  uint32_t i, j, dst, count, extra_extensions_count;
  XrResult res;
  int saved_stderr;

  TRACE("\n");

  saved_stderr = silence_openxr_loader_errors_begin();
  res = xrEnumerateInstanceExtensionProperties(layerName, propertyCapacityInput, propertyCountOutput, properties);
  silence_openxr_loader_errors_end(saved_stderr);
  if (res != XR_SUCCESS) {
    return res;
  }

  if (!properties) {
    extra_extensions_count = 0;
    for (i = 0; i < ARRAY_SIZE(substitute_extensions); ++i) {
      if (!substitute_extensions[i].remove_original || substitute_extensions[i].force_enable) {
        ++extra_extensions_count;
      }
    }

    *propertyCountOutput += extra_extensions_count;
    TRACE("%u extensions.\n", *propertyCountOutput);
    return XR_SUCCESS;
  }

  count = *propertyCountOutput;
  for (i = 0; i < count; ++i) {
    for (j = 0; j < ARRAY_SIZE(substitute_extensions); ++j) {
      if (!strcmp(properties[i].extensionName, substitute_extensions[j].linux_ext)) {
        if (substitute_extensions[j].force_enable) {
          FIXME("Force enabled extension %s already supported by the runtime.\n", substitute_extensions[j].linux_ext);
          substitute_extensions[j].force_enable = FALSE;
        }

        if (substitute_extensions[j].remove_original) {
          dst = i;
        } else {
          dst = (*propertyCountOutput)++;
        }
        strcpy(properties[dst].extensionName, substitute_extensions[j].win32_ext);
      }
    }
  }

  for (j = 0; j < ARRAY_SIZE(substitute_extensions); ++j) {
    if (substitute_extensions[j].force_enable) {
      strcpy(properties[*propertyCountOutput].extensionName, substitute_extensions[j].win32_ext);
      ++*propertyCountOutput;
    }
  }

  TRACE("Enumerated extensions:\n");
  for (i = 0; i < *propertyCountOutput; ++i) {
    TRACE("  -%s\n", properties[i].extensionName);
  }

  return XR_SUCCESS;
}

static VkPhysicalDevice get_client_physical_device( VkInstance handle, VkPhysicalDevice host_physical_device )
{
    struct vulkan_instance *instance = vulkan_instance_from_handle( handle );
    unsigned int i;

    for (i = 0; i < instance->physical_device_count; ++i)
    {
        if (instance->physical_devices[i].host.physical_device == host_physical_device)
            return instance->physical_devices[i].client.physical_device;
    }

    ERR( "Unknown native physical device: %p, instance %p, handle %p\n", host_physical_device, instance, handle );
    return NULL;
}

XrResult WINAPI wine_xrGetVulkanGraphicsDeviceKHR(XrInstance instance,
                                                  XrSystemId systemId,
                                                  VkInstance vkInstance,
                                                  VkPhysicalDevice *vkPhysicalDevice) {
  XrResult res;
  TRACE("%p, 0x%s, %p, %p\n", (void *)(uintptr_t)instance, wine_dbgstr_longlong(systemId), vkInstance, vkPhysicalDevice);
  res = g_xr_host_instance_dispatch_table.p_xrGetVulkanGraphicsDeviceKHR(
      wine_instance_from_handle(instance)->host_instance, systemId, vulkan_instance_from_handle(vkInstance)->host.instance,
      vkPhysicalDevice);
  *vkPhysicalDevice = get_client_physical_device(vkInstance, *vkPhysicalDevice);
  return res;
}

XrResult WINAPI wine_xrGetVulkanGraphicsDevice2KHR(XrInstance instance,
                                                   const XrVulkanGraphicsDeviceGetInfoKHR *getInfo,
                                                   VkPhysicalDevice *vulkanPhysicalDevice) {
  XrVulkanGraphicsDeviceGetInfoKHR our_getinfo;
  XrResult res;

  TRACE("instance %p, getInfo %p, vulkanPhysicalDevice %p.\n", (void *)(uintptr_t)instance, getInfo, vulkanPhysicalDevice);

  if (getInfo->next) {
    WARN("Unsupported chained structure %p.\n", getInfo->next);
  }

  our_getinfo = *getInfo;
  our_getinfo.vulkanInstance = vulkan_instance_from_handle(our_getinfo.vulkanInstance)->host.instance;

  res = g_xr_host_instance_dispatch_table.p_xrGetVulkanGraphicsDevice2KHR(
      wine_instance_from_handle(instance)->host_instance, &our_getinfo, vulkanPhysicalDevice);
  if (res == XR_SUCCESS) {
    *vulkanPhysicalDevice = get_client_physical_device(getInfo->vulkanInstance, *vulkanPhysicalDevice);
  }
  return res;
}

XrResult WINAPI wine_xrGetVulkanInstanceExtensionsKHR(XrInstance instance,
                                                      XrSystemId systemId,
                                                      uint32_t bufferCapacityInput,
                                                      uint32_t *bufferCountOutput,
                                                      char *buffer) {
  static const char win32_surface[] = "VK_KHR_surface VK_KHR_win32_surface";

  XrResult res;
  char internal_exts[4096];
  uint32_t size;

  TRACE("%p, 0x%s, %u, %p, %p\n", (void *)(uintptr_t)instance, wine_dbgstr_longlong(systemId), bufferCapacityInput, bufferCountOutput,
        buffer);

  /* Linux SteamVR does not return xlib_surface, but Windows SteamVR _does_
   * return win32_surface. Some games (including hello_xr) depend on that, so
   * add it here. */

  res = g_xr_host_instance_dispatch_table.p_xrGetVulkanInstanceExtensionsKHR(
      wine_instance_from_handle(instance)->host_instance, systemId, sizeof(internal_exts),
      &size, internal_exts);

  if (res)
  {
    ERR("params.result %d, size %u.\n", res, size);
    return res;
  }

  size = strlen(internal_exts) + 1;
  internal_exts[size - 1] = ' ';
  memcpy(&internal_exts[size], win32_surface, sizeof(win32_surface));
  size = strlen(internal_exts) + 1;

  *bufferCountOutput = size;
  if (bufferCapacityInput < size)
    return bufferCapacityInput ? XR_ERROR_SIZE_INSUFFICIENT : XR_SUCCESS;
  memcpy(buffer, internal_exts, size);
  TRACE("returning: %s\n", buffer);
  return XR_SUCCESS;
}

static VkResult WINAPI vk_create_instance_callback(const VkInstanceCreateInfo *create_info,
                                                   const VkAllocationCallbacks *allocator,
                                                   VkInstance *vk_instance,
                                                   void *(*pfnGetInstanceProcAddr)(VkInstance, const char *),
                                                   void *context) {
  struct vk_create_callback_context *c = context;
  wine_XrInstance *wine_instance = wine_instance_from_handle(c->wine_instance);
  XrVulkanInstanceCreateInfoKHR our_create_info;
  VkInstanceCreateInfo our_vulkan_create_info;
  const char **enabled_extensions = NULL;
  unsigned int i;
  VkResult ret;

  our_create_info = *(const XrVulkanInstanceCreateInfoKHR *)(ULONG_PTR)c->create_info;
  our_create_info.pfnGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)pfnGetInstanceProcAddr;
  our_create_info.vulkanCreateInfo = create_info;
  our_create_info.vulkanAllocator = NULL;
  wine_instance->host_vkGetInstanceProcAddr = (UINT64)(ULONG_PTR)pfnGetInstanceProcAddr;

  for (i = 0; i < create_info->enabledExtensionCount; ++i) {
    if (!strcmp(create_info->ppEnabledExtensionNames[i], "VK_KHR_surface")) {
      break;
    }
  }

  if (i == create_info->enabledExtensionCount) {
    our_vulkan_create_info = *create_info;
    our_create_info.vulkanCreateInfo = &our_vulkan_create_info;

    enabled_extensions = malloc((create_info->enabledExtensionCount + 2) * sizeof(*enabled_extensions));
    memcpy(enabled_extensions, create_info->ppEnabledExtensionNames,
           create_info->enabledExtensionCount * sizeof(*enabled_extensions));
    enabled_extensions[our_vulkan_create_info.enabledExtensionCount++] = "VK_KHR_surface";
    enabled_extensions[our_vulkan_create_info.enabledExtensionCount++] = "VK_KHR_xlib_surface";
    our_vulkan_create_info.ppEnabledExtensionNames = enabled_extensions;
  }

  c->ret = g_xr_host_instance_dispatch_table.p_xrCreateVulkanInstanceKHR(
      wine_instance->host_instance, &our_create_info, vk_instance, &ret);
  free(enabled_extensions);
  return ret;
}

typedef struct XrVulkanInstanceCreateInfoKHR32
{
    XrStructureType type;
    PTR32 next;
    XrSystemId DECLSPEC_ALIGN(8) systemId;
    XrVulkanInstanceCreateFlagsKHR DECLSPEC_ALIGN(8) createFlags;
    PTR32 pfnGetInstanceProcAddr;
    PTR32 vulkanCreateInfo;
    PTR32 vulkanAllocator;
} XrVulkanInstanceCreateInfoKHR32;

static void convert_XrVulkanInstanceCreateInfoKHR_win32_to_host(const XrVulkanInstanceCreateInfoKHR32 *in, XrVulkanInstanceCreateInfoKHR *out)
{
    if (!in) return;

    out->type = in->type;
    out->next = NULL;
    out->systemId = in->systemId;
    out->createFlags = in->createFlags;
    if (in->next)
        FIXME("Unexpected next\n");
}

static VkResult WINAPI vk_create_instance_callback32(const VkInstanceCreateInfo *create_info,
                                                   const VkAllocationCallbacks *allocator,
                                                   VkInstance *vk_instance,
                                                   void *(*pfnGetInstanceProcAddr)(VkInstance, const char *),
                                                   void *context)
{
  struct vk_create_callback_context *c = context;
  XrVulkanInstanceCreateInfoKHR xr_create_info_host;

  convert_XrVulkanInstanceCreateInfoKHR_win32_to_host((const XrVulkanInstanceCreateInfoKHR32 *)(ULONG_PTR)c->create_info, &xr_create_info_host);
  c->create_info = (ULONG_PTR)&xr_create_info_host;
  return vk_create_instance_callback(create_info, allocator, vk_instance, pfnGetInstanceProcAddr, context);
}

static VkResult WINAPI vk_create_device_callback(VkPhysicalDevice phys_dev,
                                                 const VkDeviceCreateInfo *create_info,
                                                 const VkAllocationCallbacks *allocator,
                                                 VkDevice *vk_device,
                                                 void *(*pfnGetInstanceProcAddr)(VkInstance, const char *),
                                                 void *context) {
  struct vk_create_callback_context *c = context;
  wine_XrInstance *wine_instance = wine_instance_from_handle(c->wine_instance);
  XrVulkanDeviceCreateInfoKHR our_create_info;
  VkResult ret;

  if (!wine_instance->host_vkGetInstanceProcAddr) {
    ERR("xrCreateVulkanDeviceKHR called before xrCreateVulkanInstanceKHR stored vkGetInstanceProcAddr\n");
    return VK_ERROR_INITIALIZATION_FAILED;
  }

  our_create_info = *(const XrVulkanDeviceCreateInfoKHR *)(ULONG_PTR)c->create_info;
  our_create_info.pfnGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)(ULONG_PTR)wine_instance->host_vkGetInstanceProcAddr;
  our_create_info.vulkanPhysicalDevice = phys_dev;
  our_create_info.vulkanCreateInfo = create_info;
  our_create_info.vulkanAllocator = NULL;
  c->ret = g_xr_host_instance_dispatch_table.p_xrCreateVulkanDeviceKHR(
      wine_instance->host_instance, &our_create_info, vk_device, &ret);
  return ret;
}

typedef struct XrVulkanDeviceCreateInfoKHR32
{
    XrStructureType type;
    PTR32 next;
    XrSystemId DECLSPEC_ALIGN(8) systemId;
    XrVulkanDeviceCreateFlagsKHR DECLSPEC_ALIGN(8) createFlags;
    PTR32 pfnGetInstanceProcAddr;
    PTR32 vulkanPhysicalDevice;
    PTR32 vulkanCreateInfo;
    PTR32 vulkanAllocator;
} XrVulkanDeviceCreateInfoKHR32;

static void convert_XrVulkanDeviceCreateInfoKHR_win32_to_host(const XrVulkanDeviceCreateInfoKHR32 *in, XrVulkanDeviceCreateInfoKHR *out)
{
    if (!in) return;

    out->type = in->type;
    out->next = NULL;
    out->systemId = in->systemId;
    out->createFlags = in->createFlags;
    if (in->next)
        FIXME("Unexpected next\n");
}

static VkResult WINAPI vk_create_device_callback32(VkPhysicalDevice phys_dev,
                                                 const VkDeviceCreateInfo *create_info,
                                                 const VkAllocationCallbacks *allocator,
                                                 VkDevice *vk_device,
                                                 void *(*pfnGetInstanceProcAddr)(VkInstance, const char *),
                                                 void *context)
{
  struct vk_create_callback_context *c = context;
  XrVulkanDeviceCreateInfoKHR xr_create_info_host;

  convert_XrVulkanDeviceCreateInfoKHR_win32_to_host((const XrVulkanDeviceCreateInfoKHR32 *)(ULONG_PTR)c->create_info, &xr_create_info_host);
  c->create_info = (ULONG_PTR)&xr_create_info_host;
  return vk_create_device_callback(phys_dev, create_info, allocator, vk_device, pfnGetInstanceProcAddr, context);
}

#if defined(__x86_64__)
#define XR_LOADER_ARCH "x86_64"
#elif defined(__aarch64__)
#define XR_LOADER_ARCH "aarch64"
#else
#define XR_LOADER_ARCH "i686"
#endif

static const char *json_value(const char *buf, const char *key)
{
  const char *p;

  if (!(p = strstr(buf, key))) return NULL;
  p += strlen(key);
  while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ':') ++p;
  return p;
}

/* GE: report whether the OpenXR loader would pick SteamVR, from the runtime
 * manifest's VALVE_runtime_is_steamvr key. Steam's runtime container can
 * replace the manifest with a copy that keeps only name and library_path,
 * so also recognise SteamVR's runtime library, bin/linux64/vrclient.so. */
static BOOL runtime_json_is_steamvr(const char *path)
{
  static const char lib[] = "bin/linux64/vrclient.so";
  char buf[16384];
  const char *p, *end;
  ssize_t len;
  int fd;

  if ((fd = open(path, O_RDONLY | O_CLOEXEC)) == -1) return FALSE;
  len = read(fd, buf, sizeof(buf) - 1);
  close(fd);
  if (len <= 0) return FALSE;
  buf[len] = 0;

  if ((p = json_value(buf, "\"VALVE_runtime_is_steamvr\"")))
    return !strncmp(p, "true", 4);

  if (!(p = json_value(buf, "\"library_path\"")) || *p++ != '"') return FALSE;
  if (!(end = strchr(p, '"')) || end - p < (ptrdiff_t)sizeof(lib) - 1) return FALSE;
  /* Match whole path components: "bin/..." or ".../bin/...". */
  p = end - (sizeof(lib) - 1);
  return !strncmp(p, lib, sizeof(lib) - 1) && (p[-1] == '/' || p[-1] == '"');
}

static BOOL find_active_runtime(const char *dir, char *path, size_t size)
{
  snprintf(path, size, "%s/openxr/1/active_runtime." XR_LOADER_ARCH ".json", dir);
  if (!access(path, R_OK)) return TRUE;
  snprintf(path, size, "%s/openxr/1/active_runtime.json", dir);
  return !access(path, R_OK);
}

static BOOL active_runtime_is_steamvr(void)
{
  const char *env, *dirs, *end;
  char path[PATH_MAX], dir[PATH_MAX];

  if ((env = getenv("XR_RUNTIME_JSON")) && *env)
    return runtime_json_is_steamvr(env);

  if ((env = getenv("XDG_CONFIG_HOME")) && *env)
    snprintf(dir, sizeof(dir), "%s", env);
  else if ((env = getenv("HOME")) && *env)
    snprintf(dir, sizeof(dir), "%s/.config", env);
  else
    dir[0] = 0;
  if (dir[0] && find_active_runtime(dir, path, sizeof(path)))
    return runtime_json_is_steamvr(path);

  if (!(dirs = getenv("XDG_CONFIG_DIRS")) || !*dirs) dirs = "/etc/xdg";
  while (*dirs)
  {
    if (!(end = strchr(dirs, ':'))) end = dirs + strlen(dirs);
    if (end > dirs && end - dirs < (ptrdiff_t)sizeof(dir))
    {
      memcpy(dir, dirs, end - dirs);
      dir[end - dirs] = 0;
      if (find_active_runtime(dir, path, sizeof(path)))
        return runtime_json_is_steamvr(path);
    }
    dirs = *end ? end + 1 : end;
  }

  return find_active_runtime("/etc", path, sizeof(path)) && runtime_json_is_steamvr(path);
}

NTSTATUS init_openxr(void *args) {
  struct init_openxr_params *params = args;

  params->runtime_is_steamvr = active_runtime_is_steamvr();

#ifdef _WIN64
  params->create_instance_callback = (UINT64)(ULONG_PTR)&vk_create_instance_callback;
  params->create_device_callback = (UINT64)(ULONG_PTR)&vk_create_device_callback;
#else
  params->create_instance_callback = (UINT64)(ULONG_PTR)&vk_create_instance_callback32;
  params->create_device_callback = (UINT64)(ULONG_PTR)&vk_create_device_callback32;
#endif
  return STATUS_SUCCESS;
}

NTSTATUS wow64_init_openxr(void *args)
{
  struct
  {
    UINT32 winevulkan;
    UINT64 create_instance_callback;
    UINT64 create_device_callback;
    UINT32 runtime_is_steamvr;
  }
  *params = args;

  params->runtime_is_steamvr = active_runtime_is_steamvr();
  params->create_instance_callback = (UINT64)(ULONG_PTR)&vk_create_instance_callback32;
  params->create_device_callback = (UINT64)(ULONG_PTR)&vk_create_device_callback32;
  return STATUS_SUCCESS;
}

/* Constants for time conversion - matches Wine's ntdll/unix/sync.c */
#define NANOSECONDS_IN_A_SECOND 1000000000
#define TICKSPERSEC             10000000

static LONGLONG qpc_to_monotonic_offset(void)
{
  LARGE_INTEGER qpc;
  struct timespec ts;
  LONGLONG monotonic_qpc;

  NtQueryPerformanceCounter(&qpc, NULL);
  clock_gettime(CLOCK_MONOTONIC, &ts);
  monotonic_qpc = (ULONGLONG)ts.tv_sec * TICKSPERSEC + ts.tv_nsec / (NANOSECONDS_IN_A_SECOND / TICKSPERSEC);

  return qpc.QuadPart - monotonic_qpc;
}

XrResult wine_xrConvertWin32PerformanceCounterToTimeKHR(XrInstance instance,
                                                        const LARGE_INTEGER *performanceCounter,
                                                        XrTime *time) {
  wine_XrInstance *wine_instance = wine_instance_from_handle(instance);
  struct timespec ts;
  LONGLONG monotonic_qpc;
  XrResult res;

  TRACE("instance %p, performanceCounter %p (%lld), time %p\n",
        (void *)(uintptr_t)instance, performanceCounter,
        performanceCounter ? (long long)performanceCounter->QuadPart : 0, time);

  if (!performanceCounter || !time)
    return XR_ERROR_VALIDATION_FAILURE;

  if (!p_xrConvertTimespecTimeToTimeKHR) {
    WARN("XR_KHR_convert_timespec_time not available, cannot convert time.\n");
    return XR_ERROR_FUNCTION_UNSUPPORTED;
  }

  monotonic_qpc = performanceCounter->QuadPart - qpc_to_monotonic_offset();

  ts.tv_sec = monotonic_qpc / TICKSPERSEC;
  ts.tv_nsec = (monotonic_qpc % TICKSPERSEC) * (NANOSECONDS_IN_A_SECOND / TICKSPERSEC);

  res = p_xrConvertTimespecTimeToTimeKHR(wine_instance->host_instance, &ts, time);
  if (res != XR_SUCCESS)
    WARN("xrConvertTimespecTimeToTimeKHR failed: %d\n", res);

  return res;
}

XrResult wine_xrConvertTimeToWin32PerformanceCounterKHR(XrInstance instance,
                                                        XrTime time,
                                                        LARGE_INTEGER *performanceCounter) {
  wine_XrInstance *wine_instance = wine_instance_from_handle(instance);
  struct timespec ts;
  LONGLONG monotonic_qpc;
  XrResult res;

  TRACE("instance %p, time %lld, performanceCounter %p\n",
        (void *)(uintptr_t)instance, (long long)time, performanceCounter);

  if (!performanceCounter)
    return XR_ERROR_VALIDATION_FAILURE;

  if (!p_xrConvertTimeToTimespecTimeKHR) {
    WARN("XR_KHR_convert_timespec_time not available, cannot convert time.\n");
    return XR_ERROR_FUNCTION_UNSUPPORTED;
  }

  res = p_xrConvertTimeToTimespecTimeKHR(wine_instance->host_instance, time, &ts);
  if (res != XR_SUCCESS) {
    WARN("xrConvertTimeToTimespecTimeKHR failed: %d\n", res);
    return res;
  }

  monotonic_qpc = (ULONGLONG)ts.tv_sec * TICKSPERSEC +
                  ts.tv_nsec / (NANOSECONDS_IN_A_SECOND / TICKSPERSEC);
  performanceCounter->QuadPart = monotonic_qpc + qpc_to_monotonic_offset();

  return XR_SUCCESS;
}

XrResult is_available_instance_function(wine_XrInstance *wine_instance, const char *name)
{
  static const char *always_supported[] =
  {
    "xrGetD3D11GraphicsRequirementsKHR",
    "xrGetD3D12GraphicsRequirementsKHR",
    "xrConvertTimeToWin32PerformanceCounterKHR",
    "xrConvertWin32PerformanceCounterToTimeKHR",
  };
  PFN_xrVoidFunction fn;
  unsigned int i;
  int saved_stderr = -1;
  XrResult ret;

  for (i = 0; i < ARRAY_SIZE(always_supported); ++i)
  {
    if (!strcmp(name, always_supported[i]))
      return XR_SUCCESS;
  }

  saved_stderr = silence_openxr_loader_errors_begin();
  ret = xrGetInstanceProcAddr(wine_instance ? wine_instance->host_instance : (XrInstance)0, name, &fn);
  silence_openxr_loader_errors_end(saved_stderr);
  return ret;
}

#ifdef _WIN64
NTSTATUS is_available_instance_function_openxr(void *args)
{
  struct is_available_instance_function_openxr_params *params = args;
  wine_XrInstance *wine_instance = wine_instance_from_handle(params->instance);

  params->ret = is_available_instance_function(wine_instance, params->name);
  return STATUS_SUCCESS;
}
#endif

NTSTATUS is_available_instance_function_openxr32(void *arg)
{
    struct
    {
        XrInstance instance;
        UINT32 name;
        XrResult ret;
    } *params = arg;
    wine_XrInstance *wine_instance = wine_instance_from_handle(params->instance);
    params->ret = is_available_instance_function(wine_instance, UlongToPtr(params->name));
    return STATUS_SUCCESS;
}
