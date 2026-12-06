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

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

#include "reone/game/menupresentation.h"
#include "reone/graphics/options.h"
#include "reone/graphics/vulkanprobe.h"

using namespace reone;
using namespace reone::graphics;

namespace {

class TemporaryCfgFile {
public:
    TemporaryCfgFile() :
        path(std::filesystem::temp_directory_path() /
             ("reone-vulkanprobe-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".cfg")) {
    }

    ~TemporaryCfgFile() {
        std::error_code error;
        std::filesystem::remove(path, error);
        auto temporary = path;
        temporary += ".tmp";
        std::filesystem::remove(temporary, error);
    }

    void write(const std::string &content) const {
        std::ofstream output(path, std::ios::binary);
        output << content;
    }

    std::string read() const {
        std::ifstream input(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input), {});
    }

    std::filesystem::path path;
};

VulkanDeviceCandidate makeCandidate(const std::string &name,
                                    VulkanDeviceKind kind,
                                    int gfx,
                                    int cmp,
                                    bool rayQuery = false,
                                    bool accelStruct = false,
                                    bool extMemWin32 = false) {
    VulkanDeviceCandidate candidate;
    candidate.name = name;
    candidate.kind = kind;
    candidate.graphicsQueueFamily = gfx;
    candidate.computeQueueFamily = cmp;
    candidate.rayQuerySupported = rayQuery;
    candidate.accelerationStructureSupported = accelStruct;
    candidate.externalMemoryWin32Supported = extMemWin32;
    return candidate;
}

} // namespace

TEST(VulkanProbe, renderer_backend_defaults_and_round_trips_in_configuration) {
    const GraphicsOptions defaults;
    EXPECT_EQ(RendererBackend::OpenGL, defaults.rendererBackend);

    for (QualityPreset preset : {QualityPreset::Low, QualityPreset::Medium, QualityPreset::High}) {
        GraphicsOptions opts;
        opts.rendererBackend = RendererBackend::Vulkan;
        applyQualityPreset(opts, preset);
        EXPECT_EQ(RendererBackend::Vulkan, opts.rendererBackend);
    }

    EXPECT_EQ(RendererBackend::OpenGL, parseRendererBackend("opengl"));
    EXPECT_EQ(RendererBackend::OpenGL, parseRendererBackend("gl"));
    EXPECT_EQ(RendererBackend::OpenGL, parseRendererBackend("0"));
    EXPECT_EQ(RendererBackend::Vulkan, parseRendererBackend("vulkan"));
    EXPECT_EQ(RendererBackend::Vulkan, parseRendererBackend("vk"));
    EXPECT_EQ(RendererBackend::Vulkan, parseRendererBackend("1"));
    EXPECT_FALSE(parseRendererBackend("dx12").has_value());
    EXPECT_STREQ("opengl", rendererBackendName(RendererBackend::OpenGL));
    EXPECT_STREQ("vulkan", rendererBackendName(RendererBackend::Vulkan));

    TemporaryCfgFile cfg;
    cfg.write("# kept\n");

    GraphicsOptions vulkanOpts;
    vulkanOpts.rendererBackend = RendererBackend::Vulkan;
    game::saveGraphicsOptions(cfg.path, vulkanOpts);
    EXPECT_NE(std::string::npos, cfg.read().find("renderer=vulkan"));
    EXPECT_NE(std::string::npos, cfg.read().find("# kept"));

    GraphicsOptions openglOpts;
    openglOpts.rendererBackend = RendererBackend::OpenGL;
    game::saveGraphicsOptions(cfg.path, openglOpts);
    EXPECT_NE(std::string::npos, cfg.read().find("renderer=opengl"));
}

TEST(VulkanProbe, selectBestVulkanDevice_handles_empty_and_unusable_candidates) {
    EXPECT_EQ(-1, selectBestVulkanDevice({}));

    const std::vector<VulkanDeviceCandidate> missingQueues {
        makeCandidate("NoGfx", VulkanDeviceKind::DiscreteGpu, -1, 0, true, true, true),
        makeCandidate("NoCmp", VulkanDeviceKind::DiscreteGpu, 0, -1, true, true, true),
    };
    EXPECT_EQ(-1, selectBestVulkanDevice(missingQueues));
}

TEST(VulkanProbe, selectBestVulkanDevice_ranks_device_kind_capabilities_and_tie_break) {
    const std::vector<VulkanDeviceCandidate> tierOrder {
        makeCandidate("CPU", VulkanDeviceKind::Cpu, 0, 0, true, true, true),
        makeCandidate("Other", VulkanDeviceKind::Other, 0, 0, true, true, true),
        makeCandidate("Virtual", VulkanDeviceKind::VirtualGpu, 0, 0, true, true, true),
        makeCandidate("Integrated", VulkanDeviceKind::IntegratedGpu, 0, 0, true, true, true),
        makeCandidate("DiscreteNoRT", VulkanDeviceKind::DiscreteGpu, 0, 0, false, false, false),
    };
    EXPECT_EQ(4, selectBestVulkanDevice(tierOrder));

    const std::vector<VulkanDeviceCandidate> rtPreference {
        makeCandidate("DiscretePlain", VulkanDeviceKind::DiscreteGpu, 0, 0, false, true, true),
        makeCandidate("DiscreteRayQuery", VulkanDeviceKind::DiscreteGpu, 0, 0, true, false, false),
    };
    EXPECT_EQ(1, selectBestVulkanDevice(rtPreference));

    const std::vector<VulkanDeviceCandidate> tieBreak {
        makeCandidate("FirstDiscreteRT", VulkanDeviceKind::DiscreteGpu, 0, 0, true, true, true),
        makeCandidate("SecondDiscreteRT", VulkanDeviceKind::DiscreteGpu, 0, 0, true, true, true),
    };
    EXPECT_EQ(0, selectBestVulkanDevice(tieBreak));
}

TEST(VulkanProbe, formatVulkanProbeSummary_formats_unavailable_and_available_results) {
    VulkanProbeResult unavailable;
    unavailable.available = false;
    unavailable.reason = "vulkan-1.dll not found";
    const std::string unavailableSummary = formatVulkanProbeSummary(unavailable);
    EXPECT_EQ(std::string::npos, unavailableSummary.find('\n'));
    EXPECT_NE(std::string::npos, unavailableSummary.find("unavailable"));
    EXPECT_NE(std::string::npos, unavailableSummary.find("vulkan-1.dll not found"));

    VulkanProbeResult ready;
    ready.available = true;
    ready.deviceCreated = true;
    ready.deviceName = "NVIDIA GeForce RTX 5070 Ti";
    ready.deviceKind = VulkanDeviceKind::DiscreteGpu;
    ready.apiVersionMajor = 1;
    ready.apiVersionMinor = 4;
    ready.apiVersionPatch = 303;
    ready.physicalDeviceCount = 1;
    ready.graphicsQueueFamily = 0;
    ready.computeQueueFamily = 2;
    ready.rayQuerySupported = true;
    ready.accelerationStructureSupported = true;
    ready.externalMemoryWin32Supported = true;
    ready.reason = "ok";
    const std::string readySummary = formatVulkanProbeSummary(ready);
    EXPECT_EQ(std::string::npos, readySummary.find('\n'));
    EXPECT_NE(std::string::npos, readySummary.find("NVIDIA GeForce RTX 5070 Ti"));
    EXPECT_NE(std::string::npos, readySummary.find("1.4.303"));
    EXPECT_NE(std::string::npos, readySummary.find("rayQuery=yes"));
    EXPECT_NE(std::string::npos, readySummary.find("device=ok"));

    VulkanProbeResult devFailed = ready;
    devFailed.deviceCreated = false;
    devFailed.reason = "vkCreateDevice failed (VkResult=-7)";
    const std::string failedSummary = formatVulkanProbeSummary(devFailed);
    EXPECT_NE(std::string::npos, failedSummary.find("device=failed"));
    EXPECT_NE(std::string::npos, failedSummary.find("VkResult=-7"));
}

TEST(VulkanProbe, probeVulkan_runs_safely_on_host) {
    const VulkanProbeResult result = probeVulkan();
    const std::string summary = formatVulkanProbeSummary(result);
    std::cout << summary << std::endl;

    EXPECT_FALSE(summary.empty());
    if (result.available) {
        EXPECT_FALSE(result.deviceName.empty());
        EXPECT_GE(result.physicalDeviceCount, 1u);
        EXPECT_GE(result.graphicsQueueFamily, 0);
        EXPECT_GE(result.computeQueueFamily, 0);
        EXPECT_GE(result.apiVersionMajor, 1u);
    }
    if (result.reason == "ok") {
        EXPECT_TRUE(result.deviceCreated);
    } else {
        EXPECT_FALSE(result.reason.empty());
    }
}
