/*
 * Copyright (c) 2026 The reone project contributors
 * Copyright (c) 2026 dr-blitz
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "reone/graphics/vulkanprobe.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <tuple>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#define VKAPI_CALL __stdcall
#else
#include <dlfcn.h>
#define VKAPI_CALL
#endif

namespace reone {

namespace graphics {

namespace {

static_assert(sizeof(void *) == 8, "Vulkan C ABI declarations assume 64-bit pointers");

using VkResult = int32_t;
using VkBool32 = uint32_t;
using VkFlags = uint32_t;
using VkStructureType = uint32_t;
using VkInstance = void *;
using VkPhysicalDevice = void *;
using VkDevice = void *;

constexpr VkResult kVkSuccess = 0;

constexpr VkStructureType kVkStructureTypeApplicationInfo = 0;
constexpr VkStructureType kVkStructureTypeInstanceCreateInfo = 1;
constexpr VkStructureType kVkStructureTypeDeviceQueueCreateInfo = 2;
constexpr VkStructureType kVkStructureTypeDeviceCreateInfo = 3;

constexpr uint32_t kVkQueueGraphicsBit = 0x00000001u;
constexpr uint32_t kVkQueueComputeBit = 0x00000002u;

constexpr uint32_t makeApiVersion(uint32_t variant, uint32_t major, uint32_t minor, uint32_t patch) {
    return (variant << 29) | (major << 22) | (minor << 12) | patch;
}

constexpr uint32_t kVkApiVersion11 = makeApiVersion(0, 1, 1, 0);

constexpr uint32_t apiVersionMajor(uint32_t version) {
    return (version >> 22) & 0x7Fu;
}

constexpr uint32_t apiVersionMinor(uint32_t version) {
    return (version >> 12) & 0x3FFu;
}

constexpr uint32_t apiVersionPatch(uint32_t version) {
    return version & 0xFFFu;
}

struct VkApplicationInfo {
    VkStructureType sType {kVkStructureTypeApplicationInfo};
    const void *pNext {nullptr};
    const char *pApplicationName {nullptr};
    uint32_t applicationVersion {0};
    const char *pEngineName {nullptr};
    uint32_t engineVersion {0};
    uint32_t apiVersion {0};
};

static_assert(sizeof(VkApplicationInfo) == 48);

struct VkInstanceCreateInfo {
    VkStructureType sType {kVkStructureTypeInstanceCreateInfo};
    const void *pNext {nullptr};
    VkFlags flags {0};
    const VkApplicationInfo *pApplicationInfo {nullptr};
    uint32_t enabledLayerCount {0};
    const char *const *ppEnabledLayerNames {nullptr};
    uint32_t enabledExtensionCount {0};
    const char *const *ppEnabledExtensionNames {nullptr};
};

static_assert(sizeof(VkInstanceCreateInfo) == 64);

// Opaque storage for VkPhysicalDeviceProperties (824 bytes, 8-byte aligned on x64); only the leading fields are read.
struct alignas(8) VkPhysicalDevicePropertiesBuffer {
    uint32_t apiVersion {0};
    uint32_t driverVersion {0};
    uint32_t vendorID {0};
    uint32_t deviceID {0};
    uint32_t deviceType {0};
    char deviceName[256] {};
    uint8_t pipelineCacheUUID[16] {};
    uint8_t limitsAndSparse[1024] {};
};

static_assert(offsetof(VkPhysicalDevicePropertiesBuffer, apiVersion) == 0);
static_assert(offsetof(VkPhysicalDevicePropertiesBuffer, driverVersion) == 4);
static_assert(offsetof(VkPhysicalDevicePropertiesBuffer, vendorID) == 8);
static_assert(offsetof(VkPhysicalDevicePropertiesBuffer, deviceID) == 12);
static_assert(offsetof(VkPhysicalDevicePropertiesBuffer, deviceType) == 16);
static_assert(offsetof(VkPhysicalDevicePropertiesBuffer, deviceName) == 20);
static_assert(offsetof(VkPhysicalDevicePropertiesBuffer, pipelineCacheUUID) == 276);
static_assert(alignof(VkPhysicalDevicePropertiesBuffer) >= 8);
static_assert(sizeof(VkPhysicalDevicePropertiesBuffer) >= 824);

struct VkExtent3D {
    uint32_t width {0};
    uint32_t height {0};
    uint32_t depth {0};
};

struct VkQueueFamilyProperties {
    VkFlags queueFlags {0};
    uint32_t queueCount {0};
    uint32_t timestampValidBits {0};
    VkExtent3D minImageTransferGranularity {};
};

static_assert(sizeof(VkQueueFamilyProperties) == 24);

struct VkExtensionProperties {
    char extensionName[256] {};
    uint32_t specVersion {0};
};

static_assert(sizeof(VkExtensionProperties) == 260);

struct VkDeviceQueueCreateInfo {
    VkStructureType sType {kVkStructureTypeDeviceQueueCreateInfo};
    const void *pNext {nullptr};
    VkFlags flags {0};
    uint32_t queueFamilyIndex {0};
    uint32_t queueCount {0};
    const float *pQueuePriorities {nullptr};
};

static_assert(sizeof(VkDeviceQueueCreateInfo) == 40);

struct VkDeviceCreateInfo {
    VkStructureType sType {kVkStructureTypeDeviceCreateInfo};
    const void *pNext {nullptr};
    VkFlags flags {0};
    uint32_t queueCreateInfoCount {0};
    const VkDeviceQueueCreateInfo *pQueueCreateInfos {nullptr};
    uint32_t enabledLayerCount {0};
    const char *const *ppEnabledLayerNames {nullptr};
    uint32_t enabledExtensionCount {0};
    const char *const *ppEnabledExtensionNames {nullptr};
    const void *pEnabledFeatures {nullptr};
};

static_assert(sizeof(VkDeviceCreateInfo) == 72);

using PFN_vkVoidFunction = void(VKAPI_CALL *)();
using PFN_vkGetInstanceProcAddr = PFN_vkVoidFunction(VKAPI_CALL *)(VkInstance, const char *);
using PFN_vkCreateInstance = VkResult(VKAPI_CALL *)(const VkInstanceCreateInfo *, const void *, VkInstance *);
using PFN_vkDestroyInstance = void(VKAPI_CALL *)(VkInstance, const void *);
using PFN_vkEnumeratePhysicalDevices = VkResult(VKAPI_CALL *)(VkInstance, uint32_t *, VkPhysicalDevice *);
using PFN_vkGetPhysicalDeviceProperties = void(VKAPI_CALL *)(VkPhysicalDevice, VkPhysicalDevicePropertiesBuffer *);
using PFN_vkGetPhysicalDeviceQueueFamilyProperties = void(VKAPI_CALL *)(VkPhysicalDevice, uint32_t *, VkQueueFamilyProperties *);
using PFN_vkEnumerateDeviceExtensionProperties = VkResult(VKAPI_CALL *)(VkPhysicalDevice, const char *, uint32_t *, VkExtensionProperties *);
using PFN_vkCreateDevice = VkResult(VKAPI_CALL *)(VkPhysicalDevice, const VkDeviceCreateInfo *, const void *, VkDevice *);
using PFN_vkDestroyDevice = void(VKAPI_CALL *)(VkDevice, const void *);

class VulkanLibraryGuard {
public:
    VulkanLibraryGuard() {
#ifdef _WIN32
        _handle = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
#else
        _handle = dlopen("libvulkan.so.1", RTLD_LAZY | RTLD_LOCAL);
        if (!_handle) {
            _handle = dlopen("libvulkan.so", RTLD_LAZY | RTLD_LOCAL);
        }
#endif
    }

    ~VulkanLibraryGuard() {
        if (_handle) {
#ifdef _WIN32
            FreeLibrary(_handle);
#else
            dlclose(_handle);
#endif
        }
    }

    VulkanLibraryGuard(const VulkanLibraryGuard &) = delete;
    VulkanLibraryGuard &operator=(const VulkanLibraryGuard &) = delete;

    bool loaded() const {
        return _handle != nullptr;
    }

    PFN_vkGetInstanceProcAddr getInstanceProcAddr() const {
        if (!_handle) {
            return nullptr;
        }
#ifdef _WIN32
        return reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(_handle, "vkGetInstanceProcAddr"));
#else
        return reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(_handle, "vkGetInstanceProcAddr"));
#endif
    }

private:
#ifdef _WIN32
    HMODULE _handle {nullptr};
#else
    void *_handle {nullptr};
#endif
};

class VkInstanceGuard {
public:
    VkInstanceGuard(VkInstance instance, PFN_vkDestroyInstance destroyFn) :
        _instance(instance),
        _destroyFn(destroyFn) {
    }

    ~VkInstanceGuard() {
        if (_instance && _destroyFn) {
            _destroyFn(_instance, nullptr);
        }
    }

    VkInstanceGuard(const VkInstanceGuard &) = delete;
    VkInstanceGuard &operator=(const VkInstanceGuard &) = delete;

    VkInstance get() const {
        return _instance;
    }

private:
    VkInstance _instance {nullptr};
    PFN_vkDestroyInstance _destroyFn {nullptr};
};

class VkDeviceGuard {
public:
    VkDeviceGuard(VkDevice device, PFN_vkDestroyDevice destroyFn) :
        _device(device),
        _destroyFn(destroyFn) {
    }

    ~VkDeviceGuard() {
        if (_device && _destroyFn) {
            _destroyFn(_device, nullptr);
        }
    }

    VkDeviceGuard(const VkDeviceGuard &) = delete;
    VkDeviceGuard &operator=(const VkDeviceGuard &) = delete;

private:
    VkDevice _device {nullptr};
    PFN_vkDestroyDevice _destroyFn {nullptr};
};

template <typename Fn>
Fn resolveProc(PFN_vkGetInstanceProcAddr getProcAddr, VkInstance instance, const char *name) {
    return reinterpret_cast<Fn>(getProcAddr(instance, name));
}

VulkanDeviceKind mapDeviceKind(uint32_t deviceType) {
    switch (deviceType) {
    case 1:
        return VulkanDeviceKind::IntegratedGpu;
    case 2:
        return VulkanDeviceKind::DiscreteGpu;
    case 3:
        return VulkanDeviceKind::VirtualGpu;
    case 4:
        return VulkanDeviceKind::Cpu;
    default:
        return VulkanDeviceKind::Other;
    }
}

const char *deviceKindName(VulkanDeviceKind kind) {
    switch (kind) {
    case VulkanDeviceKind::DiscreteGpu:
        return "discrete";
    case VulkanDeviceKind::IntegratedGpu:
        return "integrated";
    case VulkanDeviceKind::VirtualGpu:
        return "virtual";
    case VulkanDeviceKind::Cpu:
        return "cpu";
    case VulkanDeviceKind::Other:
    default:
        return "other";
    }
}

int deviceKindTier(VulkanDeviceKind kind) {
    switch (kind) {
    case VulkanDeviceKind::DiscreteGpu:
        return 4;
    case VulkanDeviceKind::IntegratedGpu:
        return 3;
    case VulkanDeviceKind::VirtualGpu:
        return 2;
    case VulkanDeviceKind::Other:
        return 1;
    case VulkanDeviceKind::Cpu:
    default:
        return 0;
    }
}

} // namespace

int selectBestVulkanDevice(const std::vector<VulkanDeviceCandidate> &candidates) {
    int bestIndex = -1;
    auto bestScore = std::make_tuple(-1, false, false, false);

    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const auto &c = candidates[i];
        if (c.graphicsQueueFamily < 0 || c.computeQueueFamily < 0) {
            continue;
        }
        const auto score = std::make_tuple(
            deviceKindTier(c.kind),
            c.rayQuerySupported,
            c.accelerationStructureSupported,
            c.externalMemoryWin32Supported);
        if (bestIndex < 0 || score > bestScore) {
            bestIndex = static_cast<int>(i);
            bestScore = score;
        }
    }

    return bestIndex;
}

std::string formatVulkanProbeSummary(const VulkanProbeResult &result) {
    std::ostringstream oss;
    if (!result.available) {
        oss << "Vulkan probe: unavailable (" << (result.reason.empty() ? "unknown error" : result.reason) << ")";
        return oss.str();
    }

    oss << "Vulkan probe: "
        << (result.deviceName.empty() ? "unknown device" : result.deviceName)
        << " (" << deviceKindName(result.deviceKind)
        << ", Vulkan " << result.apiVersionMajor << "." << result.apiVersionMinor << "." << result.apiVersionPatch
        << ", devices=" << result.physicalDeviceCount
        << ", gfx=" << result.graphicsQueueFamily
        << ", cmp=" << result.computeQueueFamily
        << ", rayQuery=" << (result.rayQuerySupported ? "yes" : "no")
        << ", accelStruct=" << (result.accelerationStructureSupported ? "yes" : "no")
        << ", extMemWin32=" << (result.externalMemoryWin32Supported ? "yes" : "no")
        << ", device=" << (result.deviceCreated ? "ok" : ("failed: " + (result.reason.empty() ? "unknown error" : result.reason)))
        << ")";
    return oss.str();
}

VulkanProbeResult probeVulkan() {
    VulkanProbeResult result;

    VulkanLibraryGuard library;
    if (!library.loaded()) {
#ifdef _WIN32
        result.reason = "Vulkan loader vulkan-1.dll not found (no Vulkan driver installed)";
#else
        result.reason = "Vulkan loader libvulkan.so.1 not found (no Vulkan driver installed)";
#endif
        return result;
    }

    const auto getInstanceProcAddr = library.getInstanceProcAddr();
    if (!getInstanceProcAddr) {
        result.reason = "vkGetInstanceProcAddr symbol missing";
        return result;
    }

    const auto createInstance = resolveProc<PFN_vkCreateInstance>(getInstanceProcAddr, nullptr, "vkCreateInstance");
    if (!createInstance) {
        result.reason = "vkCreateInstance symbol missing";
        return result;
    }

    VkApplicationInfo appInfo;
    appInfo.pApplicationName = "kotor-modern";
    appInfo.applicationVersion = 1;
    appInfo.pEngineName = "reone";
    appInfo.engineVersion = 1;
    appInfo.apiVersion = kVkApiVersion11;

    VkInstanceCreateInfo instanceInfo;
    instanceInfo.pApplicationInfo = &appInfo;

    VkInstance rawInstance = nullptr;
    const VkResult createInstanceRes = createInstance(&instanceInfo, nullptr, &rawInstance);
    if (createInstanceRes != kVkSuccess || !rawInstance) {
        result.reason = "vkCreateInstance failed (VkResult=" + std::to_string(createInstanceRes) + ")";
        return result;
    }

    const auto destroyInstance = resolveProc<PFN_vkDestroyInstance>(getInstanceProcAddr, rawInstance, "vkDestroyInstance");
    if (!destroyInstance) {
        result.reason = "vkDestroyInstance symbol missing (instance cannot be destroyed)";
        return result;
    }
    VkInstanceGuard instanceGuard(rawInstance, destroyInstance);

    const auto enumeratePhysicalDevices =
        resolveProc<PFN_vkEnumeratePhysicalDevices>(getInstanceProcAddr, rawInstance, "vkEnumeratePhysicalDevices");
    const auto getPhysicalDeviceProperties =
        resolveProc<PFN_vkGetPhysicalDeviceProperties>(getInstanceProcAddr, rawInstance, "vkGetPhysicalDeviceProperties");
    const auto getQueueFamilyProperties =
        resolveProc<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(getInstanceProcAddr, rawInstance, "vkGetPhysicalDeviceQueueFamilyProperties");
    const auto enumerateDeviceExtensions =
        resolveProc<PFN_vkEnumerateDeviceExtensionProperties>(getInstanceProcAddr, rawInstance, "vkEnumerateDeviceExtensionProperties");
    const auto createDevice =
        resolveProc<PFN_vkCreateDevice>(getInstanceProcAddr, rawInstance, "vkCreateDevice");
    const auto destroyDevice =
        resolveProc<PFN_vkDestroyDevice>(getInstanceProcAddr, rawInstance, "vkDestroyDevice");

    if (!enumeratePhysicalDevices || !getPhysicalDeviceProperties || !getQueueFamilyProperties ||
        !enumerateDeviceExtensions || !createDevice || !destroyDevice) {
        result.reason = "required Vulkan instance symbols missing";
        return result;
    }

    uint32_t deviceCount = 0;
    const VkResult enumCountRes = enumeratePhysicalDevices(rawInstance, &deviceCount, nullptr);
    if (enumCountRes != kVkSuccess) {
        result.reason = "vkEnumeratePhysicalDevices count query failed (VkResult=" + std::to_string(enumCountRes) + ")";
        return result;
    }
    if (deviceCount == 0) {
        result.reason = "Vulkan loader reports no physical devices";
        return result;
    }

    std::vector<VkPhysicalDevice> physicalDevices(deviceCount, nullptr);
    const VkResult enumDevicesRes = enumeratePhysicalDevices(rawInstance, &deviceCount, physicalDevices.data());
    if (enumDevicesRes < 0 || deviceCount == 0) {
        result.reason = "vkEnumeratePhysicalDevices device query failed (VkResult=" + std::to_string(enumDevicesRes) + ")";
        return result;
    }
    physicalDevices.resize(deviceCount);
    result.physicalDeviceCount = physicalDevices.size();

    std::vector<VulkanDeviceCandidate> candidates;
    candidates.reserve(physicalDevices.size());

    for (VkPhysicalDevice physDev : physicalDevices) {
        VkPhysicalDevicePropertiesBuffer props;
        getPhysicalDeviceProperties(physDev, &props);
        props.deviceName[sizeof(props.deviceName) - 1] = '\0';

        VulkanDeviceCandidate candidate;
        candidate.name = props.deviceName;
        candidate.kind = mapDeviceKind(props.deviceType);
        candidate.vendorId = props.vendorID;
        candidate.deviceId = props.deviceID;
        candidate.apiVersionMajor = apiVersionMajor(props.apiVersion);
        candidate.apiVersionMinor = apiVersionMinor(props.apiVersion);
        candidate.apiVersionPatch = apiVersionPatch(props.apiVersion);

        uint32_t queueFamilyCount = 0;
        getQueueFamilyProperties(physDev, &queueFamilyCount, nullptr);
        if (queueFamilyCount > 0) {
            std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
            getQueueFamilyProperties(physDev, &queueFamilyCount, queueFamilies.data());
            queueFamilies.resize(queueFamilyCount);

            int dedicatedCompute = -1;
            int anyCompute = -1;
            for (uint32_t q = 0; q < queueFamilyCount; ++q) {
                const auto &qf = queueFamilies[q];
                if (qf.queueCount == 0) {
                    continue;
                }
                if (candidate.graphicsQueueFamily < 0 && (qf.queueFlags & kVkQueueGraphicsBit) != 0) {
                    candidate.graphicsQueueFamily = static_cast<int>(q);
                }
                if ((qf.queueFlags & kVkQueueComputeBit) != 0) {
                    if (anyCompute < 0) {
                        anyCompute = static_cast<int>(q);
                    }
                    if (dedicatedCompute < 0 && (qf.queueFlags & kVkQueueGraphicsBit) == 0) {
                        dedicatedCompute = static_cast<int>(q);
                    }
                }
            }
            candidate.computeQueueFamily = dedicatedCompute >= 0 ? dedicatedCompute : anyCompute;
        }

        uint32_t extensionCount = 0;
        if (enumerateDeviceExtensions(physDev, nullptr, &extensionCount, nullptr) == kVkSuccess && extensionCount > 0) {
            std::vector<VkExtensionProperties> extensions(extensionCount);
            if (enumerateDeviceExtensions(physDev, nullptr, &extensionCount, extensions.data()) >= 0) {
                extensions.resize(extensionCount);
                for (const auto &ext : extensions) {
                    if (std::strncmp(ext.extensionName, "VK_KHR_ray_query", sizeof(ext.extensionName)) == 0) {
                        candidate.rayQuerySupported = true;
                    } else if (std::strncmp(ext.extensionName, "VK_KHR_acceleration_structure", sizeof(ext.extensionName)) == 0) {
                        candidate.accelerationStructureSupported = true;
                    } else if (std::strncmp(ext.extensionName, "VK_KHR_external_memory_win32", sizeof(ext.extensionName)) == 0) {
                        candidate.externalMemoryWin32Supported = true;
                    }
                }
            }
        }

        candidates.push_back(std::move(candidate));
    }

    const int bestIdx = selectBestVulkanDevice(candidates);
    if (bestIdx < 0) {
        result.reason = "no Vulkan physical device with graphics and compute queues";
        return result;
    }

    const auto &best = candidates[static_cast<std::size_t>(bestIdx)];
    result.available = true;
    result.deviceName = best.name;
    result.deviceKind = best.kind;
    result.vendorId = best.vendorId;
    result.deviceId = best.deviceId;
    result.apiVersionMajor = best.apiVersionMajor;
    result.apiVersionMinor = best.apiVersionMinor;
    result.apiVersionPatch = best.apiVersionPatch;
    result.graphicsQueueFamily = best.graphicsQueueFamily;
    result.computeQueueFamily = best.computeQueueFamily;
    result.rayQuerySupported = best.rayQuerySupported;
    result.accelerationStructureSupported = best.accelerationStructureSupported;
    result.externalMemoryWin32Supported = best.externalMemoryWin32Supported;

    const float queuePriority = 1.0f;
    std::vector<uint32_t> uniqueQueueFamilies;
    uniqueQueueFamilies.push_back(static_cast<uint32_t>(best.graphicsQueueFamily));
    if (best.computeQueueFamily != best.graphicsQueueFamily) {
        uniqueQueueFamilies.push_back(static_cast<uint32_t>(best.computeQueueFamily));
    }

    std::vector<VkDeviceQueueCreateInfo> queueInfos;
    queueInfos.reserve(uniqueQueueFamilies.size());
    for (uint32_t familyIndex : uniqueQueueFamilies) {
        VkDeviceQueueCreateInfo queueInfo;
        queueInfo.queueFamilyIndex = familyIndex;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &queuePriority;
        queueInfos.push_back(queueInfo);
    }

    VkDeviceCreateInfo deviceInfo;
    deviceInfo.queueCreateInfoCount = static_cast<uint32_t>(queueInfos.size());
    deviceInfo.pQueueCreateInfos = queueInfos.data();

    VkDevice rawDevice = nullptr;
    const VkResult createDeviceRes = createDevice(physicalDevices[static_cast<std::size_t>(bestIdx)], &deviceInfo, nullptr, &rawDevice);
    if (createDeviceRes != kVkSuccess || !rawDevice) {
        result.deviceCreated = false;
        result.reason = "vkCreateDevice failed (VkResult=" + std::to_string(createDeviceRes) + ")";
        return result;
    }

    VkDeviceGuard deviceGuard(rawDevice, destroyDevice);
    result.deviceCreated = true;
    result.reason = "ok";
    return result;
}

} // namespace graphics

} // namespace reone
