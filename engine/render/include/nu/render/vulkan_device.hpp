#pragma once

#include <volk.h>

#include <vk_mem_alloc.h>

#include <VkBootstrap.h>
#include <vector>

struct SDL_Window;

namespace nu {

struct AllocatedBuffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VmaAllocationInfo info{};
};

struct AllocatedImage {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VkExtent3D extent{};
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t mipLevels = 1;
};

class VulkanDevice {
public:
    VulkanDevice() = default;
    ~VulkanDevice();

    VulkanDevice(const VulkanDevice&) = delete;
    VulkanDevice& operator=(const VulkanDevice&) = delete;

    /// `validate`: with the validation layers (dev and debug builds only; they cost most of a frame's CPU time).
    void init(SDL_Window* window, bool validate = false);
    void shutdown();

    [[nodiscard]] VkInstance instance() const { return instance_; }
    [[nodiscard]] VkPhysicalDevice physicalDevice() const { return physicalDevice_; }
    [[nodiscard]] VkDevice device() const { return device_; }
    [[nodiscard]] VkQueue graphicsQueue() const { return graphicsQueue_; }
    [[nodiscard]] uint32_t graphicsQueueFamily() const { return graphicsQueueFamily_; }
    [[nodiscard]] VkSurfaceKHR surface() const { return surface_; }
    [[nodiscard]] VmaAllocator allocator() const { return allocator_; }
    [[nodiscard]] VkCommandPool commandPool() const { return commandPool_; }

    AllocatedBuffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VmaMemoryUsage memoryUsage,
                                 VmaAllocationCreateFlags flags = 0);
    void destroyBuffer(AllocatedBuffer& buffer);
    /// Destroy a buffer that a recording or in-flight frame may still use: it is freed after
    /// `frames` more calls to collectRetiredBuffers().
    void retireBuffer(AllocatedBuffer& buffer, int frames);
    /// Once per frame, after waiting on that frame's fence.
    void collectRetiredBuffers();

    AllocatedImage createImage(VkExtent3D extent, VkFormat format, VkImageUsageFlags usage,
                               VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT, uint32_t mipLevels = 1,
                               VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT);
    void destroyImage(AllocatedImage& image);

    void immediateSubmit(void (*fn)(VkCommandBuffer, void*), void* userdata);
    template <typename Fn>
    void immediateSubmit(Fn&& fn) {
        immediateSubmit(
            [](VkCommandBuffer cmd, void* ud) {
                (*static_cast<Fn*>(ud))(cmd);
            },
            &fn);
    }

private:
    struct RetiredBuffer {
        AllocatedBuffer buffer;
        int framesLeft = 0;
    };

    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT debugMessenger_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    uint32_t graphicsQueueFamily_ = 0;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VmaAllocator allocator_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkFence immediateFence_ = VK_NULL_HANDLE;
    std::vector<RetiredBuffer> retiredBuffers_;
};

} // namespace nu
