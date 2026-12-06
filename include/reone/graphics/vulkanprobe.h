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

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace reone {

namespace graphics {

enum class VulkanDeviceKind {
    Other = 0,
    IntegratedGpu = 1,
    DiscreteGpu = 2,
    VirtualGpu = 3,
    Cpu = 4
};

struct VulkanDeviceCandidate {
    std::string name;
    VulkanDeviceKind kind {VulkanDeviceKind::Other};
    uint32_t vendorId {0};
    uint32_t deviceId {0};
    uint32_t apiVersionMajor {0};
    uint32_t apiVersionMinor {0};
    uint32_t apiVersionPatch {0};
    int graphicsQueueFamily {-1};
    int computeQueueFamily {-1};
    bool rayQuerySupported {false};
    bool accelerationStructureSupported {false};
    bool externalMemoryWin32Supported {false};
};

struct VulkanProbeResult {
    bool available {false};
    bool deviceCreated {false};
    std::string deviceName;
    VulkanDeviceKind deviceKind {VulkanDeviceKind::Other};
    uint32_t vendorId {0};
    uint32_t deviceId {0};
    uint32_t apiVersionMajor {0};
    uint32_t apiVersionMinor {0};
    uint32_t apiVersionPatch {0};
    int graphicsQueueFamily {-1};
    int computeQueueFamily {-1};
    bool rayQuerySupported {false};
    bool accelerationStructureSupported {false};
    bool externalMemoryWin32Supported {false};
    std::size_t physicalDeviceCount {0};
    std::string reason;
};

/** Returns index of the highest-ranked usable candidate (must have graphics+compute queues), or -1 if none. */
int selectBestVulkanDevice(const std::vector<VulkanDeviceCandidate> &candidates);

/** Formats a concise single-line summary for engine logs and docs. */
std::string formatVulkanProbeSummary(const VulkanProbeResult &result);

/** Dynamically probes Vulkan 1.1+ driver/GPU/ray-query readiness via headless VkInstance + VkDevice creation. */
VulkanProbeResult probeVulkan();

} // namespace graphics

} // namespace reone
