#include "nu/render/renderer.hpp"

#include "nu/core/log.hpp"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <cstdint>
#include <cstring>
#include <system_error>
#include <vector>

namespace nu {
namespace {

void barrier(VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
             VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage,
             VkAccessFlags2 dstAccess) {
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = srcStage;
    b.srcAccessMask = srcAccess;
    b.dstStageMask = dstStage;
    b.dstAccessMask = dstAccess;
    b.oldLayout = oldLayout;
    b.newLayout = newLayout;
    b.image = image;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.layerCount = 1;

    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}

[[nodiscard]] bool isBgr(VkFormat format) {
    return format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_B8G8R8A8_UNORM;
}

} // namespace

void Renderer::requestScreenshot(std::filesystem::path path) {
    pendingScreenshot_ = std::move(path);
    screenshotRecorded_ = false;
}

/// Called at the end of a frame, with the swapchain image in COLOR_ATTACHMENT_OPTIMAL.
/// Leaves the image in PRESENT_SRC_KHR.
void Renderer::recordScreenshotCopy(VkCommandBuffer cmd) {
    const VkExtent2D extent = swapchain_.extent();
    const VkDeviceSize size = static_cast<VkDeviceSize>(extent.width) * extent.height * 4;
    screenshotBuffer_ = device_.createBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_AUTO,
                                             VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                                                 VMA_ALLOCATION_CREATE_MAPPED_BIT);
    screenshotExtent_ = extent;

    VkImage image = swapchain_.images()[imageIndex_];
    barrier(cmd, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);

    VkBufferImageCopy region{};
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.layerCount = 1;
    region.imageExtent = {extent.width, extent.height, 1};
    vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, screenshotBuffer_.buffer, 1, &region);

    barrier(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, 0);
    screenshotRecorded_ = true;
}

/// Called after the frame that recorded the copy has been submitted.
void Renderer::writeScreenshot() {
    vkDeviceWaitIdle(device_.device());
    vmaInvalidateAllocation(device_.allocator(), screenshotBuffer_.allocation, 0, VK_WHOLE_SIZE);

    const uint32_t w = screenshotExtent_.width;
    const uint32_t h = screenshotExtent_.height;
    std::vector<uint8_t> pixels(static_cast<size_t>(w) * h * 4);
    std::memcpy(pixels.data(), screenshotBuffer_.info.pMappedData, pixels.size());
    const bool swapRb = isBgr(swapchain_.format());
    for (size_t i = 0; i < pixels.size(); i += 4) {
        if (swapRb) {
            std::swap(pixels[i], pixels[i + 2]);
        }
        pixels[i + 3] = 255; // swapchain alpha is not meaningful
    }

    const std::filesystem::path path = *pendingScreenshot_;
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    const int ok = stbi_write_png(path.string().c_str(), static_cast<int>(w), static_cast<int>(h), 4,
                                  pixels.data(), static_cast<int>(w * 4));
    if (ok) {
        NU_LOG_INFO("Screenshot saved: {} ({}x{})", path.string(), w, h);
    } else {
        NU_LOG_ERROR("Screenshot failed to write: {}", path.string());
    }

    device_.destroyBuffer(screenshotBuffer_);
    pendingScreenshot_.reset();
    screenshotRecorded_ = false;
}

} // namespace nu
