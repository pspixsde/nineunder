#include "nu/render/gpu_profiler.hpp"

#include <vector>

namespace nu {

void GpuProfiler::init(VulkanDevice& device, uint32_t framesInFlight) {
    device_ = &device;
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(device.physicalDevice(), &props);
    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device.physicalDevice(), &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(device.physicalDevice(), &count, families.data());
    if (props.limits.timestampPeriod <= 0.0f || families[device.graphicsQueueFamily()].timestampValidBits == 0) {
        return; // no timestamps here: the times stay 0
    }
    periodNs_ = props.limits.timestampPeriod;
    VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    info.queryType = VK_QUERY_TYPE_TIMESTAMP;
    info.queryCount = kQueries * framesInFlight;
    vkCreateQueryPool(device.device(), &info, nullptr, &pool_);
    written_ = {};
}

void GpuProfiler::shutdown() {
    if (pool_) {
        vkDestroyQueryPool(device_->device(), pool_, nullptr);
        pool_ = VK_NULL_HANDLE;
    }
}

void GpuProfiler::beginFrame(VkCommandBuffer cmd, uint32_t frame, FrameStats& stats) {
    if (!pool_) {
        return;
    }
    frame_ = frame;
    const uint32_t first = frame * kQueries;
    if (written_[frame] != 0) {
        std::array<std::array<uint64_t, 2>, kQueries> results{}; // value, available
        vkGetQueryPoolResults(device_->device(), pool_, first, kQueries, sizeof(results), results.data(),
                              sizeof(results[0]), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
        uint64_t last = results[0][0];
        for (size_t i = 0; i < kGpuPassCount; ++i) {
            const auto& [value, available] = results[i + 1];
            stats.passMs[i] = 0.0f;
            if ((written_[frame] & (1u << (i + 1))) != 0 && available != 0 && value >= last) {
                stats.passMs[i] = static_cast<float>(static_cast<double>(value - last) * periodNs_ * 1.0e-6);
                last = value;
            }
        }
        stats.gpuMs = static_cast<float>(static_cast<double>(last - results[0][0]) * periodNs_ * 1.0e-6);
    }
    vkCmdResetQueryPool(cmd, pool_, first, kQueries);
    vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, pool_, first);
    written_[frame] = 1u;
}

void GpuProfiler::mark(VkCommandBuffer cmd, GpuPass pass) {
    if (!pool_) {
        return;
    }
    const uint32_t query = static_cast<uint32_t>(pass) + 1;
    vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, pool_, frame_ * kQueries + query);
    written_[frame_] |= 1u << query;
}

} // namespace nu
