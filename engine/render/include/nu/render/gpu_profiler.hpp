#pragma once

#include "nu/render/vulkan_device.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace nu {

/// Parts of the frame timed on the GPU, in the order they are recorded.
enum class GpuPass : uint8_t { Shadow, Depth, Opaque, Blended, Ao, Bloom, Composite, Ui, Count };
inline constexpr size_t kGpuPassCount = static_cast<size_t>(GpuPass::Count);
inline constexpr std::array<const char*, kGpuPassCount> kGpuPassNames{"shadow", "depth", "opaque",    "blended",
                                                                      "ao",     "bloom", "composite", "ui"};

/// What the last drawn frame cost. GPU times lag by the frames in flight.
struct FrameStats {
    uint32_t drawItems = 0;       ///< Submitted by the game.
    uint32_t drawCalls = 0;       ///< Recorded for the camera (depth pre-pass not counted).
    uint32_t shadowDrawCalls = 0;
    uint64_t triangles = 0;       ///< As drawCalls: after culling.
    uint64_t shadowTriangles = 0;
    float waitMs = 0.0f;          ///< CPU blocked on the GPU or the display.
    float listMs = 0.0f;          ///< CPU: culling, batching, copying to the GPU.
    float recordMs = 0.0f;        ///< CPU: recording commands.
    float uiMs = 0.0f;            ///< CPU: from the end of the scene to the submit.
    float gpuMs = 0.0f;
    std::array<float, kGpuPassCount> passMs{};
};

/// One timestamp after each pass, per frame in flight.
class GpuProfiler {
public:
    void init(VulkanDevice& device, uint32_t framesInFlight);
    void shutdown();

    /// Call once the frame's fence has signalled: reads its last results into `stats`, then restarts it.
    void beginFrame(VkCommandBuffer cmd, uint32_t frame, FrameStats& stats);
    /// The commands recorded since the last mark were this pass. Passes may be skipped, not reordered.
    void mark(VkCommandBuffer cmd, GpuPass pass);

private:
    static constexpr uint32_t kQueries = static_cast<uint32_t>(kGpuPassCount) + 1;

    VulkanDevice* device_ = nullptr;
    VkQueryPool pool_ = VK_NULL_HANDLE;
    float periodNs_ = 1.0f;
    uint32_t frame_ = 0;
    std::array<uint32_t, 4> written_{}; ///< Per frame: bit per query.
};

} // namespace nu
