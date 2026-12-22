#include "nu/render/renderer.hpp"

#include "nu/assets/texture_loader.hpp"
#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"
#include "nu/platform/filesystem.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace nu {
namespace {

void transitionImage(VkCommandBuffer cmd, VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout,
                     VkImageAspectFlags aspect, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                     VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess) {
    VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    barrier.srcStageMask = srcStage;
    barrier.srcAccessMask = srcAccess;
    barrier.dstStageMask = dstStage;
    barrier.dstAccessMask = dstAccess;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = aspect;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.layerCount = 1;

    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(cmd, &dep);
}

/// Colour image about to be rendered (contents discarded); waits for the last use of it, which may
/// have been in the previous frame: two frames share these targets.
void toColorTarget(VkCommandBuffer cmd, VkImage image) {
    transitionImage(cmd, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_ASPECT_COLOR_BIT,
                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                    VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                    VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
}

/// Colour image finished rendering -> sampled by later fragment shaders.
void colorToSampled(VkCommandBuffer cmd, VkImage image) {
    transitionImage(cmd, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                    VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                    VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void beginColorPass(VkCommandBuffer cmd, VkImageView view, VkExtent2D extent, VkAttachmentLoadOp load,
                    VkClearColorValue clear = {}) {
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = load;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = clear;

    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea.extent = extent;
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &color;
    vkCmdBeginRendering(cmd, &rendering);

    VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor{{0, 0}, extent};
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

VkExtent2D extent2d(const AllocatedImage& image) {
    return {image.extent.width, image.extent.height};
}

struct PostPush {
    Vec4 p0{0.0f};
    Vec4 p1{0.0f};
    Vec4 p2{0.0f};
    Vec4 p3{0.0f};
};

struct MeshPush {
    Mat4 model;
    MaterialGpu material;
};
static_assert(sizeof(MeshPush) == 128, "Mesh push constants must fit the guaranteed 128 bytes");

constexpr VkShaderStageFlags kMeshPushStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

[[nodiscard]] float msSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
}

} // namespace

Renderer::~Renderer() {
    shutdown();
}

void Renderer::init(SDL_Window* window, uint32_t width, uint32_t height, bool vsync) {
    extent_ = {width, height};
    device_.init(window);
    swapchain_.init(device_, width, height, vsync);
    profiler_.init(device_, kFramesInFlight);
    shaders_.init(&device_);
    meshFactory_ = std::make_unique<MeshFactory>(device_, kFramesInFlight);

    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(device_.physicalDevice(), &props);
    const VkSampleCountFlags counts = props.limits.framebufferColorSampleCounts & props.limits.framebufferDepthSampleCounts;
    sceneSamples_ = (counts & VK_SAMPLE_COUNT_4_BIT) ? VK_SAMPLE_COUNT_4_BIT
                    : (counts & VK_SAMPLE_COUNT_2_BIT) ? VK_SAMPLE_COUNT_2_BIT
                                                       : VK_SAMPLE_COUNT_1_BIT;

    createTargets();
    createFrameResources();
    createSwapchainSync();
    createMaterialResources();
    createShadowResources();
    createPostResources();
    if (!ensureShaders()) {
        throw std::runtime_error("Failed to load shaders (expected shaders/*.spv; build the nu_shaders target)");
    }
    createPipelines();
    ready_ = true;
    NU_LOG_INFO("Renderer initialized (HDR + bloom + AO, {}x MSAA, {}x{} shadow map)", static_cast<int>(sceneSamples_),
                kShadowMapSize, kShadowMapSize);
}

void Renderer::waitIdle() {
    if (device_.device()) {
        vkDeviceWaitIdle(device_.device());
    }
}

void Renderer::shutdown() {
    if (!ready_ && !device_.device()) {
        return;
    }
    waitIdle();
    device_.destroyBuffer(screenshotBuffer_);
    destroyPipelines();
    destroyPostResources();
    destroyShadowResources();
    destroyMaterialResources();
    destroySwapchainSync();
    destroyFrameResources();
    destroyTargets();
    profiler_.shutdown();
    shaders_.shutdown();
    meshFactory_.reset();
    swapchain_.shutdown();
    device_.shutdown();
    ready_ = false;
}

void Renderer::resize(uint32_t width, uint32_t height) {
    if (width == 0 || height == 0) {
        return;
    }
    framebufferResized_ = true;
    extent_ = {width, height};
}

void Renderer::createDepth() {
    destroyDepth();
    const VkExtent2D ext = swapchain_.extent();
    depthImage_ = device_.createImage({ext.width, ext.height, 1}, VK_FORMAT_D32_SFLOAT,
                                      VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT, 1,
                                      sceneSamples_);
    depthResolved_ = device_.createImage({ext.width, ext.height, 1}, VK_FORMAT_D32_SFLOAT,
                                         VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                         VK_IMAGE_ASPECT_DEPTH_BIT);
}

void Renderer::destroyDepth() {
    device_.destroyImage(depthImage_);
    device_.destroyImage(depthResolved_);
}

void Renderer::createTargets() {
    destroyTargets();
    createDepth();
    const VkExtent2D ext = swapchain_.extent();
    constexpr VkImageUsageFlags kUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    hdrImage_ = device_.createImage({ext.width, ext.height, 1}, kHdrFormat, kUsage);
    hdrMsaaImage_ = device_.createImage({ext.width, ext.height, 1}, kHdrFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                                        VK_IMAGE_ASPECT_COLOR_BIT, 1, sceneSamples_);
    for (AllocatedImage& image : aoImages_) {
        image = device_.createImage({std::max(1u, ext.width / 2), std::max(1u, ext.height / 2), 1}, kAoFormat, kUsage);
    }
    for (int i = 0; i < kBloomLevels; ++i) {
        const uint32_t w = std::max(1u, ext.width >> (i + 1));
        const uint32_t h = std::max(1u, ext.height >> (i + 1));
        bloomImages_[static_cast<size_t>(i)] = device_.createImage({w, h, 1}, kHdrFormat, kUsage);
    }
}

void Renderer::destroyTargets() {
    destroyDepth();
    device_.destroyImage(hdrImage_);
    device_.destroyImage(hdrMsaaImage_);
    for (auto& image : aoImages_) {
        device_.destroyImage(image);
    }
    for (auto& image : bloomImages_) {
        device_.destroyImage(image);
    }
}

void Renderer::createFrameResources() {
    VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    alloc.commandPool = device_.commandPool();
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount = kFramesInFlight;

    std::array<VkCommandBuffer, kFramesInFlight> cmds{};
    vkAllocateCommandBuffers(device_.device(), &alloc, cmds.data());

    // binding 0: frame UBO, binding 1: directional shadow map (comparison sampler),
    // binding 2: joint palette for skinned draws (storage buffer).
    std::array<VkDescriptorSetLayoutBinding, 3> bindings{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[2].binding = 2;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[2].descriptorCount = 1;
    bindings[2].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
    layoutInfo.pBindings = bindings.data();
    vkCreateDescriptorSetLayout(device_.device(), &layoutInfo, nullptr, &frameSetLayout_);

    std::array<VkDescriptorPoolSize, 3> poolSizes = {{
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kFramesInFlight},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kFramesInFlight},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kFramesInFlight},
    }};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets = kFramesInFlight;
    poolInfo.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    poolInfo.pPoolSizes = poolSizes.data();
    vkCreateDescriptorPool(device_.device(), &poolInfo, nullptr, &descriptorPool_);

    for (int i = 0; i < kFramesInFlight; ++i) {
        frames_[i].cmd = cmds[static_cast<size_t>(i)];

        VkSemaphoreCreateInfo semInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        vkCreateSemaphore(device_.device(), &semInfo, nullptr, &frames_[i].imageAvailable);

        VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        vkCreateFence(device_.device(), &fenceInfo, nullptr, &frames_[i].inFlight);

        frames_[i].frameUbo =
            device_.createBuffer(sizeof(FrameConstants), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VMA_MEMORY_USAGE_AUTO,
                                 VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                     VMA_ALLOCATION_CREATE_MAPPED_BIT);
        frames_[i].jointBuffer = device_.createBuffer(
            sizeof(Mat4) * kMaxSkinJoints, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_AUTO,
            VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    }

    std::array<VkDescriptorSetLayout, kFramesInFlight> layouts{};
    layouts.fill(frameSetLayout_);
    VkDescriptorSetAllocateInfo setAlloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    setAlloc.descriptorPool = descriptorPool_;
    setAlloc.descriptorSetCount = kFramesInFlight;
    setAlloc.pSetLayouts = layouts.data();
    vkAllocateDescriptorSets(device_.device(), &setAlloc, frameSets_.data());

    for (int i = 0; i < kFramesInFlight; ++i) {
        VkDescriptorBufferInfo bufferInfo{};
        bufferInfo.buffer = frames_[i].frameUbo.buffer;
        bufferInfo.offset = 0;
        bufferInfo.range = sizeof(FrameConstants);

        VkDescriptorBufferInfo jointInfo{};
        jointInfo.buffer = frames_[i].jointBuffer.buffer;
        jointInfo.offset = 0;
        jointInfo.range = VK_WHOLE_SIZE;

        std::array<VkWriteDescriptorSet, 2> writes{};
        writes[0] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[0].dstSet = frameSets_[static_cast<size_t>(i)];
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[0].pBufferInfo = &bufferInfo;
        writes[1] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[1].dstSet = frameSets_[static_cast<size_t>(i)];
        writes[1].dstBinding = 2;
        writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[1].pBufferInfo = &jointInfo;
        vkUpdateDescriptorSets(device_.device(), static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }
}

void Renderer::destroyFrameResources() {
    for (auto& frame : frames_) {
        if (frame.imageAvailable) {
            vkDestroySemaphore(device_.device(), frame.imageAvailable, nullptr);
        }
        if (frame.inFlight) {
            vkDestroyFence(device_.device(), frame.inFlight, nullptr);
        }
        device_.destroyBuffer(frame.frameUbo);
        device_.destroyBuffer(frame.jointBuffer);
        frame = {};
    }
    if (descriptorPool_) {
        vkDestroyDescriptorPool(device_.device(), descriptorPool_, nullptr);
        descriptorPool_ = VK_NULL_HANDLE;
    }
    if (frameSetLayout_) {
        vkDestroyDescriptorSetLayout(device_.device(), frameSetLayout_, nullptr);
        frameSetLayout_ = VK_NULL_HANDLE;
    }
}

void Renderer::createSwapchainSync() {
    destroySwapchainSync();
    const size_t imageCount = swapchain_.images().size();
    renderFinished_.resize(imageCount, VK_NULL_HANDLE);

    VkSemaphoreCreateInfo semInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (VkSemaphore& sem : renderFinished_) {
        vkCreateSemaphore(device_.device(), &semInfo, nullptr, &sem);
    }
}

void Renderer::destroySwapchainSync() {
    for (VkSemaphore sem : renderFinished_) {
        if (sem) {
            vkDestroySemaphore(device_.device(), sem, nullptr);
        }
    }
    renderFinished_.clear();
}

namespace {

AllocatedImage makeSolidTexture(VulkanDevice& device, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    CpuTexture cpu;
    cpu.width = 1;
    cpu.height = 1;
    cpu.channels = 4;
    cpu.pixels = {r, g, b, a};
    return uploadTexture(device, cpu);
}

} // namespace

void Renderer::createMaterialResources() {
    VkSamplerCreateInfo samplerInfo{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.maxLod = 16.0f;
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(device_.physicalDevice(), &props);
    samplerInfo.anisotropyEnable = VK_TRUE; // the ground is seen at a grazing angle
    samplerInfo.maxAnisotropy = std::min(16.0f, props.limits.maxSamplerAnisotropy);
    vkCreateSampler(device_.device(), &samplerInfo, nullptr, &materialSampler_);

    defaultWhite_ = makeSolidTexture(device_, 255, 255, 255, 255);
    defaultNormal_ = makeSolidTexture(device_, 128, 128, 255, 255);
    defaultOrm_ = makeSolidTexture(device_, 255, 128, 0, 255); // AO=1, rough=0.5, metal=0
    defaultEmissive_ = makeSolidTexture(device_, 0, 0, 0, 255);

    std::array<VkDescriptorSetLayoutBinding, 4> bindings{};
    for (uint32_t i = 0; i < 4; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
    layoutInfo.pBindings = bindings.data();
    vkCreateDescriptorSetLayout(device_.device(), &layoutInfo, nullptr, &materialSetLayout_);

    VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 * 128};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = 128;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;
    vkCreateDescriptorPool(device_.device(), &poolInfo, nullptr, &materialDescriptorPool_);

    defaultMaterialSet_ =
        createMaterialSet(defaultWhite_.view, defaultNormal_.view, defaultOrm_.view, defaultEmissive_.view);
}

void Renderer::destroyMaterialResources() {
    defaultMaterialSet_ = VK_NULL_HANDLE;
    if (materialDescriptorPool_) {
        vkDestroyDescriptorPool(device_.device(), materialDescriptorPool_, nullptr);
        materialDescriptorPool_ = VK_NULL_HANDLE;
    }
    if (materialSetLayout_) {
        vkDestroyDescriptorSetLayout(device_.device(), materialSetLayout_, nullptr);
        materialSetLayout_ = VK_NULL_HANDLE;
    }
    if (materialSampler_) {
        vkDestroySampler(device_.device(), materialSampler_, nullptr);
        materialSampler_ = VK_NULL_HANDLE;
    }
    device_.destroyImage(defaultWhite_);
    device_.destroyImage(defaultNormal_);
    device_.destroyImage(defaultOrm_);
    device_.destroyImage(defaultEmissive_);
}

VkDescriptorSet Renderer::createMaterialSet(VkImageView baseColor, VkImageView normal, VkImageView orm,
                                            VkImageView emissive) {
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = materialDescriptorPool_;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &materialSetLayout_;
    VkDescriptorSet set = VK_NULL_HANDLE;
    if (vkAllocateDescriptorSets(device_.device(), &alloc, &set) != VK_SUCCESS) {
        throw std::runtime_error("Failed to allocate material descriptor set");
    }

    const VkImageView views[4] = {
        baseColor ? baseColor : defaultWhite_.view,
        normal ? normal : defaultNormal_.view,
        orm ? orm : defaultOrm_.view,
        emissive ? emissive : defaultEmissive_.view,
    };

    std::array<VkDescriptorImageInfo, 4> infos{};
    std::array<VkWriteDescriptorSet, 4> writes{};
    for (uint32_t i = 0; i < 4; ++i) {
        infos[i].sampler = materialSampler_;
        infos[i].imageView = views[i];
        infos[i].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[i].pImageInfo = &infos[i];
    }
    vkUpdateDescriptorSets(device_.device(), static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    return set;
}

void Renderer::createShadowResources() {
    shadowImage_ = device_.createImage({kShadowMapSize, kShadowMapSize, 1}, VK_FORMAT_D32_SFLOAT,
                                       VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                       VK_IMAGE_ASPECT_DEPTH_BIT);

    VkSamplerCreateInfo samplerInfo{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    samplerInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    samplerInfo.compareEnable = VK_TRUE;
    samplerInfo.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    vkCreateSampler(device_.device(), &samplerInfo, nullptr, &shadowSampler_);

    for (VkDescriptorSet set : frameSets_) {
        VkDescriptorImageInfo info{shadowSampler_, shadowImage_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = set;
        write.dstBinding = 1;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &info;
        vkUpdateDescriptorSets(device_.device(), 1, &write, 0, nullptr);
    }
}

void Renderer::destroyShadowResources() {
    if (shadowSampler_) {
        vkDestroySampler(device_.device(), shadowSampler_, nullptr);
        shadowSampler_ = VK_NULL_HANDLE;
    }
    device_.destroyImage(shadowImage_);
}

void Renderer::createPostResources() {
    VkSamplerCreateInfo samplerInfo{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vkCreateSampler(device_.device(), &samplerInfo, nullptr, &postSampler_);

    std::array<VkDescriptorSetLayoutBinding, 3> bindings{};
    for (uint32_t i = 0; i < 3; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
    layoutInfo.pBindings = bindings.data();
    vkCreateDescriptorSetLayout(device_.device(), &layoutInfo, nullptr, &postSetLayout_);

    constexpr uint32_t kSetCount = kBloomLevels * 2 + 3;
    VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kSetCount * 3};
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.maxSets = kSetCount;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;
    vkCreateDescriptorPool(device_.device(), &poolInfo, nullptr, &postPool_);

    std::array<VkDescriptorSetLayout, kSetCount> layouts{};
    layouts.fill(postSetLayout_);
    std::array<VkDescriptorSet, kSetCount> sets{};
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = postPool_;
    alloc.descriptorSetCount = kSetCount;
    alloc.pSetLayouts = layouts.data();
    if (vkAllocateDescriptorSets(device_.device(), &alloc, sets.data()) != VK_SUCCESS) {
        throw std::runtime_error("Failed to allocate post-process descriptor sets");
    }
    for (int i = 0; i < kBloomLevels; ++i) {
        bloomDownSets_[static_cast<size_t>(i)] = sets[static_cast<size_t>(i)];
        bloomUpSets_[static_cast<size_t>(i)] = sets[static_cast<size_t>(kBloomLevels + i)];
    }
    compositeSet_ = sets[kBloomLevels * 2];
    aoSets_ = {sets[kBloomLevels * 2 + 1], sets[kBloomLevels * 2 + 2]};

    VkPushConstantRange push{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PostPush)};
    VkPipelineLayoutCreateInfo pipelineLayoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pipelineLayoutInfo.setLayoutCount = 1;
    pipelineLayoutInfo.pSetLayouts = &postSetLayout_;
    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = &push;
    vkCreatePipelineLayout(device_.device(), &pipelineLayoutInfo, nullptr, &postLayout_);

    writePostDescriptors();
}

void Renderer::writePostDescriptors() {
    // Unused second bindings point at the default white texture so every descriptor stays valid.
    const auto write = [this](VkDescriptorSet set, VkImageView source, VkImageView bloom, VkImageView third) {
        std::array<VkDescriptorImageInfo, 3> infos{{
            {postSampler_, source, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {postSampler_, bloom, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
            {postSampler_, third, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        }};
        std::array<VkWriteDescriptorSet, 3> writes{};
        for (uint32_t i = 0; i < 3; ++i) {
            writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[i].dstSet = set;
            writes[i].dstBinding = i;
            writes[i].descriptorCount = 1;
            writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[i].pImageInfo = &infos[i];
        }
        vkUpdateDescriptorSets(device_.device(), 3, writes.data(), 0, nullptr);
    };

    const VkImageView white = defaultWhite_.view;
    for (size_t i = 0; i < bloomImages_.size(); ++i) {
        write(bloomDownSets_[i], i == 0 ? hdrImage_.view : bloomImages_[i - 1].view, white, white);
        const size_t upSource = std::min(i + 1, bloomImages_.size() - 1);
        write(bloomUpSets_[i], bloomImages_[upSource].view, white, white);
    }
    write(compositeSet_, hdrImage_.view, bloomImages_[0].view, aoImages_[1].view);
    write(aoSets_[0], depthResolved_.view, white, white);
    write(aoSets_[1], aoImages_[0].view, depthResolved_.view, white);
}

void Renderer::destroyPostResources() {
    if (postLayout_) {
        vkDestroyPipelineLayout(device_.device(), postLayout_, nullptr);
        postLayout_ = VK_NULL_HANDLE;
    }
    if (postPool_) {
        vkDestroyDescriptorPool(device_.device(), postPool_, nullptr);
        postPool_ = VK_NULL_HANDLE;
    }
    if (postSetLayout_) {
        vkDestroyDescriptorSetLayout(device_.device(), postSetLayout_, nullptr);
        postSetLayout_ = VK_NULL_HANDLE;
    }
    if (postSampler_) {
        vkDestroySampler(device_.device(), postSampler_, nullptr);
        postSampler_ = VK_NULL_HANDLE;
    }
    bloomDownSets_ = {};
    bloomUpSets_ = {};
    compositeSet_ = VK_NULL_HANDLE;
}

bool Renderer::ensureShaders() {
    const auto load = [this](const char* name) {
        const auto path = Paths::resolveShader(name);
        if (!std::filesystem::exists(path)) {
            NU_LOG_ERROR("Missing shader {}", path.string());
            return VkShaderModule{VK_NULL_HANDLE};
        }
        return shaders_.loadSpirvFile(path);
    };
    vertModule_ = load("mesh.vert.spv");
    fragModule_ = load("mesh.frag.spv");
    shadowVertModule_ = load("shadow.vert.spv");
    skinnedVertModule_ = load("skinned.vert.spv");
    skinnedShadowVertModule_ = load("skinned_shadow.vert.spv");
    postVertModule_ = load("post.vert.spv");
    bloomDownModule_ = load("bloom_down.frag.spv");
    bloomUpModule_ = load("bloom_up.frag.spv");
    compositeModule_ = load("composite.frag.spv");
    aoModule_ = load("ao.frag.spv");
    aoBlurModule_ = load("ao_blur.frag.spv");
    return vertModule_ && fragModule_ && shadowVertModule_ && skinnedVertModule_ && skinnedShadowVertModule_ &&
           postVertModule_ && bloomDownModule_ && bloomUpModule_ && compositeModule_ && aoModule_ && aoBlurModule_;
}

namespace {

/// Binding 0: Vertex. Skinned pipelines add binding 1: VertexSkin (locations 5, 6).
struct MeshVertexInput {
    std::array<VkVertexInputBindingDescription, 2> bindings{{
        {0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX},
        {1, sizeof(VertexSkin), VK_VERTEX_INPUT_RATE_VERTEX},
    }};
    std::array<VkVertexInputAttributeDescription, 7> attrs{{
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)},
        {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, color)},
        {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, tangent)},
        {5, 1, VK_FORMAT_R16G16B16A16_UINT, offsetof(VertexSkin, joints)},
        {6, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(VertexSkin, weights)},
    }};
    VkPipelineVertexInputStateCreateInfo state{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};

    /// `positionOnly`: depth-only passes read location 0 (+ the skin stream when skinned).
    explicit MeshVertexInput(bool skinned, bool positionOnly = false) {
        if (positionOnly) {
            attrs[1] = attrs[5];
            attrs[2] = attrs[6];
        }
        const uint32_t base = positionOnly ? 1u : 5u;
        state.vertexBindingDescriptionCount = skinned ? 2u : 1u;
        state.pVertexBindingDescriptions = bindings.data();
        state.vertexAttributeDescriptionCount = base + (skinned ? 2u : 0u);
        state.pVertexAttributeDescriptions = attrs.data();
    }
    MeshVertexInput(const MeshVertexInput&) = delete;
    MeshVertexInput& operator=(const MeshVertexInput&) = delete;
};

/// Fixed-function state shared by every pipeline; callers patch what differs.
struct PipelineBase {
    VkPipelineInputAssemblyStateCreateInfo inputAssembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    VkPipelineMultisampleStateCreateInfo msaa{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState blendAttachment{};
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    std::array<VkDynamicState, 2> dynamicStates{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    VkFormat colorFormat = VK_FORMAT_UNDEFINED;

    PipelineBase() {
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        viewport.viewportCount = 1;
        viewport.scissorCount = 1;
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = VK_CULL_MODE_BACK_BIT;
        raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        raster.lineWidth = 1.0f;
        msaa.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        blendAttachment.colorWriteMask =
            VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        blend.attachmentCount = 1;
        blend.pAttachments = &blendAttachment;
        dynamic.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
        dynamic.pDynamicStates = dynamicStates.data();
    }
    PipelineBase(const PipelineBase&) = delete;
    PipelineBase& operator=(const PipelineBase&) = delete;

    void setColorFormat(VkFormat format) {
        colorFormat = format;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachmentFormats = &colorFormat;
    }

    VkGraphicsPipelineCreateInfo info(const VkPipelineShaderStageCreateInfo* stages, uint32_t stageCount,
                                      const VkPipelineVertexInputStateCreateInfo* vertexInput,
                                      VkPipelineLayout layout) {
        VkGraphicsPipelineCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pipelineInfo.pNext = &rendering;
        pipelineInfo.stageCount = stageCount;
        pipelineInfo.pStages = stages;
        pipelineInfo.pVertexInputState = vertexInput;
        pipelineInfo.pInputAssemblyState = &inputAssembly;
        pipelineInfo.pViewportState = &viewport;
        pipelineInfo.pRasterizationState = &raster;
        pipelineInfo.pMultisampleState = &msaa;
        pipelineInfo.pDepthStencilState = &depth;
        pipelineInfo.pColorBlendState = &blend;
        pipelineInfo.pDynamicState = &dynamic;
        pipelineInfo.layout = layout;
        return pipelineInfo;
    }
};

VkPipelineShaderStageCreateInfo shaderStage(VkShaderStageFlagBits stage, VkShaderModule module,
                                            const VkSpecializationInfo* spec = nullptr) {
    VkPipelineShaderStageCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    info.stage = stage;
    info.module = module;
    info.pName = "main";
    info.pSpecializationInfo = spec;
    return info;
}

VkPipeline buildPipeline(VkDevice device, const VkGraphicsPipelineCreateInfo& info, const char* what) {
    VkPipeline pipeline = VK_NULL_HANDLE;
    if (vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline) != VK_SUCCESS) {
        throw std::runtime_error(std::string("Failed to create pipeline: ") + what);
    }
    return pipeline;
}

} // namespace

VkPipeline Renderer::createMeshPipeline(BlendMode mode, bool skinned) {
    const int32_t modeValue = static_cast<int32_t>(mode);
    VkSpecializationMapEntry entry{0, 0, sizeof(int32_t)};
    VkSpecializationInfo spec{1, &entry, sizeof(int32_t), &modeValue};
    const std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
        shaderStage(VK_SHADER_STAGE_VERTEX_BIT, skinned ? skinnedVertModule_ : vertModule_),
        shaderStage(VK_SHADER_STAGE_FRAGMENT_BIT, fragModule_, &spec),
    };
    MeshVertexInput vertexInput(skinned);
    PipelineBase base;
    base.setColorFormat(kHdrFormat);
    base.rendering.depthAttachmentFormat = depthImage_.format;
    base.msaa.rasterizationSamples = sceneSamples_;
    base.depth.depthTestEnable = VK_TRUE;
    base.depth.depthCompareOp = VK_COMPARE_OP_LESS;
    base.depth.depthWriteEnable = mode == BlendMode::Opaque ? VK_TRUE : VK_FALSE;

    auto& b = base.blendAttachment;
    if (mode == BlendMode::Alpha) {
        b.blendEnable = VK_TRUE;
        b.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        b.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        b.colorBlendOp = VK_BLEND_OP_ADD;
        b.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        b.alphaBlendOp = VK_BLEND_OP_ADD;
    } else if (mode == BlendMode::Additive) {
        b.blendEnable = VK_TRUE;
        b.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        b.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        b.colorBlendOp = VK_BLEND_OP_ADD;
        b.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        b.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    return buildPipeline(device_.device(), base.info(stages.data(), 2, &vertexInput.state, pipelineLayout_),
                         "mesh");
}

VkPipeline Renderer::createShadowPipeline(bool skinned) {
    const VkPipelineShaderStageCreateInfo stage =
        shaderStage(VK_SHADER_STAGE_VERTEX_BIT, skinned ? skinnedShadowVertModule_ : shadowVertModule_);
    MeshVertexInput vertexInput(skinned, true); // depth-only: position (location 0) + skin stream
    PipelineBase base;
    base.rendering.depthAttachmentFormat = shadowImage_.format;
    base.raster.cullMode = VK_CULL_MODE_NONE; // thin/open greybox geometry still casts
    base.raster.depthBiasEnable = VK_TRUE;
    base.raster.depthBiasConstantFactor = 1.25f;
    base.raster.depthBiasSlopeFactor = 1.75f;
    base.depth.depthTestEnable = VK_TRUE;
    base.depth.depthWriteEnable = VK_TRUE;
    base.depth.depthCompareOp = VK_COMPARE_OP_LESS;
    base.blend.attachmentCount = 0;
    return buildPipeline(device_.device(), base.info(&stage, 1, &vertexInput.state, pipelineLayout_), "shadow");
}

VkPipeline Renderer::createFullscreenPipeline(VkShaderModule frag, VkFormat format, bool additive) {
    const std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
        shaderStage(VK_SHADER_STAGE_VERTEX_BIT, postVertModule_),
        shaderStage(VK_SHADER_STAGE_FRAGMENT_BIT, frag),
    };
    VkPipelineVertexInputStateCreateInfo noVertices{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    PipelineBase base;
    base.setColorFormat(format);
    base.raster.cullMode = VK_CULL_MODE_NONE;
    if (additive) {
        auto& b = base.blendAttachment;
        b.blendEnable = VK_TRUE;
        b.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        b.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        b.colorBlendOp = VK_BLEND_OP_ADD;
        b.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        b.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    return buildPipeline(device_.device(), base.info(stages.data(), 2, &noVertices, postLayout_), "post");
}

void Renderer::createPipelines() {
    VkPushConstantRange push{kMeshPushStages, 0, sizeof(MeshPush)};
    std::array<VkDescriptorSetLayout, 2> setLayouts = {frameSetLayout_, materialSetLayout_};
    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layoutInfo.setLayoutCount = static_cast<uint32_t>(setLayouts.size());
    layoutInfo.pSetLayouts = setLayouts.data();
    layoutInfo.pushConstantRangeCount = 1;
    layoutInfo.pPushConstantRanges = &push;
    vkCreatePipelineLayout(device_.device(), &layoutInfo, nullptr, &pipelineLayout_);

    pipeline_ = createMeshPipeline(BlendMode::Opaque);
    alphaPipeline_ = createMeshPipeline(BlendMode::Alpha);
    additivePipeline_ = createMeshPipeline(BlendMode::Additive);
    shadowPipeline_ = createShadowPipeline();
    skinnedPipeline_ = createMeshPipeline(BlendMode::Opaque, true);
    skinnedAlphaPipeline_ = createMeshPipeline(BlendMode::Alpha, true);
    skinnedAdditivePipeline_ = createMeshPipeline(BlendMode::Additive, true);
    skinnedShadowPipeline_ = createShadowPipeline(true);
    bloomDownPipeline_ = createFullscreenPipeline(bloomDownModule_, kHdrFormat, false);
    bloomUpPipeline_ = createFullscreenPipeline(bloomUpModule_, kHdrFormat, true);
    compositePipeline_ = createFullscreenPipeline(compositeModule_, swapchain_.format(), false);
    aoPipeline_ = createFullscreenPipeline(aoModule_, kAoFormat, false);
    aoBlurPipeline_ = createFullscreenPipeline(aoBlurModule_, kAoFormat, false);
}

void Renderer::destroyPipelines() {
    for (VkPipeline* pipeline : {&pipeline_, &alphaPipeline_, &additivePipeline_, &shadowPipeline_, &skinnedPipeline_,
                                 &skinnedAlphaPipeline_, &skinnedAdditivePipeline_, &skinnedShadowPipeline_,
                                 &bloomDownPipeline_, &bloomUpPipeline_, &compositePipeline_, &aoPipeline_,
                                 &aoBlurPipeline_}) {
        if (*pipeline) {
            vkDestroyPipeline(device_.device(), *pipeline, nullptr);
            *pipeline = VK_NULL_HANDLE;
        }
    }
    if (pipelineLayout_) {
        vkDestroyPipelineLayout(device_.device(), pipelineLayout_, nullptr);
        pipelineLayout_ = VK_NULL_HANDLE;
    }
}

void Renderer::waitForFrame() {
    const auto start = std::chrono::steady_clock::now();
    vkWaitForFences(device_.device(), 1, &frames_[frameIndex_].inFlight, VK_TRUE, UINT64_MAX);
    stats_.waitMs = msSince(start);
}

void Renderer::beginFrame() {
    if (shaders_.pollHotReload()) {
        vkDeviceWaitIdle(device_.device());
        destroyPipelines();
        if (!ensureShaders()) {
            throw std::runtime_error("Shader hot reload failed: missing SPIR-V");
        }
        createPipelines();
    }

    if (framebufferResized_) {
        vkDeviceWaitIdle(device_.device());
        swapchain_.resize(extent_.width, extent_.height);
        createTargets();
        writePostDescriptors();
        createSwapchainSync();
        framebufferResized_ = false;
    }

    FrameData& frame = frames_[frameIndex_];
    vkWaitForFences(device_.device(), 1, &frame.inFlight, VK_TRUE, UINT64_MAX);

    // This frame's fence guards everything it writes, and the acquire semaphore guards the image. Don't
    // also wait per image: fences are reused, so that would wait for the frame just submitted.
    const auto acquireStart = std::chrono::steady_clock::now();
    auto image = swapchain_.acquireNext(frame.imageAvailable);
    if (!image) {
        framebufferResized_ = true;
        frameActive_ = false;
        return;
    }
    imageIndex_ = *image;
    stats_.waitMs += msSince(acquireStart);

    device_.collectRetiredBuffers();
    vkResetFences(device_.device(), 1, &frame.inFlight);
    vkResetCommandBuffer(frame.cmd, 0);

    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(frame.cmd, &begin);
    profiler_.beginFrame(frame.cmd, frameIndex_, stats_);
    stats_.drawItems = stats_.drawCalls = stats_.shadowDrawCalls = 0;
    stats_.triangles = stats_.shadowTriangles = 0;
    frameActive_ = true;
}

void Renderer::drawScene(const Camera& camera, const RenderScene& scene) {
    FrameData& frame = frames_[frameIndex_];
    if (!frameActive_ || !frame.cmd) {
        return;
    }

    // Directional light frustum fitted to a fixed sphere (stable, no shimmer).
    const Vec3 lightDir = glm::normalize(scene.lightDir);
    const float radius = std::max(scene.shadow.radius, 1.0f);
    const Vec3 up = std::abs(lightDir.y) > 0.99f ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{0.0f, 1.0f, 0.0f};
    const Mat4 lightView = glm::lookAt(scene.shadow.center - lightDir * (radius * 2.0f), scene.shadow.center, up);
    const Mat4 lightProj = glm::ortho(-radius, radius, -radius, radius, 0.0f, radius * 4.0f);

    FrameConstants constants{};
    constants.viewProj = camera.viewProjection();
    constants.view = camera.view();
    constants.lightViewProj = lightProj * lightView;
    constants.cameraPos = Vec4{camera.position(), scene.time};
    constants.lightDir = Vec4{lightDir, scene.shadow.enabled ? scene.shadow.strength : 0.0f};
    constants.lightColor = Vec4{scene.lightColor, scene.lightWrap};
    constants.fogColor = Vec4{scene.fogColor, scene.fogDensity};
    constants.fogParams = Vec4{scene.fogHeightDensity, scene.fogHeightFalloff, scene.fogBaseHeight, scene.fogMax};
    const size_t lightCount = std::min(scene.pointLights.size(), static_cast<size_t>(kMaxPointLights));
    constants.ambientColor = Vec4{scene.ambientColor, static_cast<float>(lightCount)};
    constants.ambientGround = Vec4{scene.ambientGroundColor, 0.0f};
    constants.shadowParams = Vec4{1.0f / static_cast<float>(kShadowMapSize), scene.shadow.depthBias,
                                  scene.shadow.normalOffset, 0.0f};
    constants.fillDir = Vec4{glm::normalize(scene.fillDir), 0.0f};
    constants.fillColor = Vec4{scene.fillColor, 0.0f};
    constants.skyGlow = Vec4{scene.skyGlow, scene.skyClouds};
    for (size_t i = 0; i < lightCount; ++i) {
        const PointLight& light = scene.pointLights[i];
        constants.pointLights[i].posRadius = Vec4{light.position, std::max(light.radius, 0.01f)};
        constants.pointLights[i].colorIntensity = Vec4{light.color, light.intensity};
    }
    std::memcpy(frame.frameUbo.info.pMappedData, &constants, sizeof(constants));
    uploadSkinPalettes(scene);

    stats_.drawItems = static_cast<uint32_t>(scene.draws.size());
    recordShadowPass(frame.cmd, scene);
    profiler_.mark(frame.cmd, GpuPass::Shadow);
    recordMainPass(frame.cmd, camera, scene);
    profiler_.mark(frame.cmd, GpuPass::Blended);
    recordAo(frame.cmd, camera, scene);
    profiler_.mark(frame.cmd, GpuPass::Ao);
    recordBloom(frame.cmd, scene.post);
    profiler_.mark(frame.cmd, GpuPass::Bloom);
    recordComposite(frame.cmd, scene);
    profiler_.mark(frame.cmd, GpuPass::Composite);
}

void Renderer::uploadSkinPalettes(const RenderScene& scene) {
    skinOffsets_.assign(scene.draws.size(), -1);
    auto* dst = static_cast<Mat4*>(frames_[frameIndex_].jointBuffer.info.pMappedData);
    uint32_t used = 0;
    // Draws of one model share a palette span: upload it once.
    std::vector<std::pair<const Mat4*, int32_t>> uploaded;
    for (size_t i = 0; i < scene.draws.size(); ++i) {
        const DrawItem& item = scene.draws[i];
        if (item.skinPalette.empty() || !item.mesh || !item.mesh->skinned()) {
            continue;
        }
        const auto seen = std::find_if(uploaded.begin(), uploaded.end(),
                                       [&](const auto& u) { return u.first == item.skinPalette.data(); });
        if (seen != uploaded.end()) {
            skinOffsets_[i] = seen->second;
            continue;
        }
        const auto count = static_cast<uint32_t>(item.skinPalette.size());
        if (used + count > kMaxSkinJoints) {
            if (!skinOverflowWarned_) {
                NU_LOG_WARN("Skin palette buffer full ({} joints): extra skinned draws use their bind pose",
                            kMaxSkinJoints);
                skinOverflowWarned_ = true;
            }
            continue;
        }
        std::memcpy(dst + used, item.skinPalette.data(), sizeof(Mat4) * count);
        skinOffsets_[i] = static_cast<int32_t>(used);
        uploaded.emplace_back(item.skinPalette.data(), static_cast<int32_t>(used));
        used += count;
    }
}

int32_t Renderer::skinOffset(const RenderScene& scene, const DrawItem& item) const {
    const auto index = static_cast<size_t>(&item - scene.draws.data());
    return index < skinOffsets_.size() ? skinOffsets_[index] : -1;
}

void Renderer::recordShadowPass(VkCommandBuffer cmd, const RenderScene& scene) {
    // Always run (even when disabled) so the map is cleared and in the sampled layout.
    transitionImage(cmd, shadowImage_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_ASPECT_DEPTH_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
                    VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);

    VkRenderingAttachmentInfo depthAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depthAttachment.imageView = shadowImage_.view;
    depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depthAttachment.clearValue.depthStencil = {1.0f, 0};

    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea.extent = {kShadowMapSize, kShadowMapSize};
    rendering.layerCount = 1;
    rendering.pDepthAttachment = &depthAttachment;
    vkCmdBeginRendering(cmd, &rendering);

    if (scene.shadow.enabled) {
        VkViewport viewport{0.0f, 0.0f, static_cast<float>(kShadowMapSize), static_cast<float>(kShadowMapSize),
                            0.0f, 1.0f};
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        VkRect2D scissor{{0, 0}, {kShadowMapSize, kShadowMapSize}};
        vkCmdSetScissor(cmd, 0, 1, &scissor);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 0, 1,
                                &frameSets_[frameIndex_], 0, nullptr);
        VkPipeline boundPipeline = VK_NULL_HANDLE;
        for (const DrawItem& item : scene.draws) {
            if (!item.mesh || item.mesh->indexCount == 0 || item.blend != BlendMode::Opaque || !item.castShadow) {
                continue;
            }
            const int32_t skin = skinOffset(scene, item);
            VkPipeline pipeline = skin >= 0 ? skinnedShadowPipeline_ : shadowPipeline_;
            if (pipeline != boundPipeline) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
                boundPipeline = pipeline;
            }
            MeshPush push{item.transform, item.material};
            push.material.emissive.w = static_cast<float>(std::max(skin, 0));
            vkCmdPushConstants(cmd, pipelineLayout_, kMeshPushStages, 0, sizeof(push), &push);
            const std::array<VkBuffer, 2> buffers = {item.mesh->vertexBuffer.buffer, item.mesh->skinBuffer.buffer};
            const std::array<VkDeviceSize, 2> offsets = {0, 0};
            vkCmdBindVertexBuffers(cmd, 0, skin >= 0 ? 2u : 1u, buffers.data(), offsets.data());
            vkCmdBindIndexBuffer(cmd, item.mesh->indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, item.mesh->indexCount, 1, 0, 0, 0);
            ++stats_.shadowDrawCalls;
            stats_.shadowTriangles += item.mesh->indexCount / 3;
        }
    }
    vkCmdEndRendering(cmd);

    transitionImage(cmd, shadowImage_.image, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT,
                    VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void Renderer::recordMainPass(VkCommandBuffer cmd, const Camera& camera, const RenderScene& scene) {
    const bool msaa = sceneSamples_ != VK_SAMPLE_COUNT_1_BIT;
    toColorTarget(cmd, hdrImage_.image);
    if (msaa) {
        toColorTarget(cmd, hdrMsaaImage_.image);
    }
    transitionImage(cmd, depthResolved_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_ASPECT_DEPTH_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                        VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                    VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                        VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    transitionImage(cmd, depthImage_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_ASPECT_DEPTH_BIT,
                    VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT |
                        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);

    const VkExtent2D extent = extent2d(hdrImage_);
    VkRenderingAttachmentInfo colorAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    colorAttachment.imageView = msaa ? hdrMsaaImage_.view : hdrImage_.view;
    colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp = msaa ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
    if (msaa) {
        colorAttachment.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        colorAttachment.resolveImageView = hdrImage_.view;
        colorAttachment.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    colorAttachment.clearValue.color = {
        {scene.clearColor.r, scene.clearColor.g, scene.clearColor.b, scene.clearColor.a}};

    VkRenderingAttachmentInfo depthAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    // Without MSAA the scene draws straight into the depth the AO pass reads.
    depthAttachment.imageView = msaa ? depthImage_.view : depthResolved_.view;
    depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = msaa ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
    if (msaa) {
        depthAttachment.resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
        depthAttachment.resolveImageView = depthResolved_.view;
        depthAttachment.resolveImageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    }
    depthAttachment.clearValue.depthStencil = {1.0f, 0};

    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea.extent = extent;
    rendering.layerCount = 1;
    rendering.colorAttachmentCount = 1;
    rendering.pColorAttachments = &colorAttachment;
    rendering.pDepthAttachment = &depthAttachment;
    vkCmdBeginRendering(cmd, &rendering);

    VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor{{0, 0}, extent};
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 0, 1, &frameSets_[frameIndex_],
                            0, nullptr);

    VkPipeline boundPipeline = VK_NULL_HANDLE;
    VkDescriptorSet boundMaterial = VK_NULL_HANDLE;
    const auto draw = [&](const DrawItem& item) {
        const int32_t skin = skinOffset(scene, item);
        VkPipeline pipeline = VK_NULL_HANDLE;
        if (skin >= 0) {
            pipeline = item.blend == BlendMode::Alpha      ? skinnedAlphaPipeline_
                       : item.blend == BlendMode::Additive ? skinnedAdditivePipeline_
                                                           : skinnedPipeline_;
        } else {
            pipeline = item.blend == BlendMode::Alpha      ? alphaPipeline_
                       : item.blend == BlendMode::Additive ? additivePipeline_
                                                           : pipeline_;
        }
        if (pipeline != boundPipeline) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            boundPipeline = pipeline;
        }
        VkDescriptorSet matSet = item.materialSet ? item.materialSet : defaultMaterialSet_;
        if (matSet != boundMaterial) {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 1, 1, &matSet, 0,
                                    nullptr);
            boundMaterial = matSet;
        }
        MeshPush push{item.transform, item.material};
        if (skin >= 0) {
            push.material.emissive.w = static_cast<float>(skin);
        }
        vkCmdPushConstants(cmd, pipelineLayout_, kMeshPushStages, 0, sizeof(push), &push);
        const std::array<VkBuffer, 2> buffers = {item.mesh->vertexBuffer.buffer, item.mesh->skinBuffer.buffer};
        const std::array<VkDeviceSize, 2> offsets = {0, 0};
        vkCmdBindVertexBuffers(cmd, 0, skin >= 0 ? 2u : 1u, buffers.data(), offsets.data());
        vkCmdBindIndexBuffer(cmd, item.mesh->indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmd, item.mesh->indexCount, 1, 0, 0, 0);
        ++stats_.drawCalls;
        stats_.triangles += item.mesh->indexCount / 3;
    };

    // Opaque first (submission order), then blended draws sorted far-to-near.
    std::vector<std::pair<float, const DrawItem*>> blended;
    const Vec3 eye = camera.position();
    for (const DrawItem& item : scene.draws) {
        if (!item.mesh || item.mesh->indexCount == 0) {
            continue;
        }
        if (item.blend == BlendMode::Opaque) {
            draw(item);
        } else {
            const Vec3 d = Vec3{item.transform[3]} - eye;
            blended.emplace_back(glm::dot(d, d), &item);
        }
    }
    profiler_.mark(cmd, GpuPass::Opaque);
    std::stable_sort(blended.begin(), blended.end(),
                     [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& [dist, item] : blended) {
        draw(*item);
    }

    vkCmdEndRendering(cmd);
    colorToSampled(cmd, hdrImage_.image);
    // Resolves count as colour-attachment writes, whatever the aspect.
    transitionImage(cmd, depthResolved_.image, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                    VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void Renderer::recordAo(VkCommandBuffer cmd, const Camera& camera, const RenderScene& scene) {
    const bool enabled = scene.post.aoIntensity > 0.0f;
    const Mat4& proj = camera.projection();
    for (size_t i = 0; i < aoImages_.size(); ++i) {
        const AllocatedImage& target = aoImages_[i];
        toColorTarget(cmd, target.image);
        const VkClearColorValue white{{1.0f, 1.0f, 1.0f, 1.0f}}; // off: the composite reads "unoccluded"
        beginColorPass(cmd, target.view, extent2d(target), VK_ATTACHMENT_LOAD_OP_CLEAR, white);
        if (enabled) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, i == 0 ? aoPipeline_ : aoBlurPipeline_);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postLayout_, 0, 1, &aoSets_[i], 0, nullptr);
            PostPush push;
            push.p0 = Vec4{1.0f / proj[0][0], 1.0f / proj[1][1], scene.post.aoRadius, scene.post.aoIntensity};
            push.p1 = Vec4{proj[2][2], proj[3][2], std::abs(proj[1][1]) * 0.5f, scene.fogDensity + scene.fogHeightDensity * 0.5f};
            vkCmdPushConstants(cmd, postLayout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
            vkCmdDraw(cmd, 3, 1, 0, 0);
        }
        vkCmdEndRendering(cmd);
        colorToSampled(cmd, target.image);
    }
}

void Renderer::recordBloom(VkCommandBuffer cmd, const PostSettings& post) {
    AllocatedImage& first = bloomImages_[0];
    if (!post.bloom || post.bloomIntensity <= 0.0f) {
        // Composite still samples level 0: keep it valid and black.
        toColorTarget(cmd, first.image);
        beginColorPass(cmd, first.view, extent2d(first), VK_ATTACHMENT_LOAD_OP_CLEAR);
        vkCmdEndRendering(cmd);
        colorToSampled(cmd, first.image);
        return;
    }

    // Downsample chain: HDR -> level 0 (with threshold) -> ... -> level N-1.
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomDownPipeline_);
    for (size_t i = 0; i < bloomImages_.size(); ++i) {
        const AllocatedImage& target = bloomImages_[i];
        const AllocatedImage& source = i == 0 ? hdrImage_ : bloomImages_[i - 1];
        toColorTarget(cmd, target.image);
        beginColorPass(cmd, target.view, extent2d(target), VK_ATTACHMENT_LOAD_OP_DONT_CARE);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postLayout_, 0, 1, &bloomDownSets_[i], 0,
                                nullptr);
        PostPush push;
        push.p0 = Vec4{1.0f / static_cast<float>(source.extent.width), 1.0f / static_cast<float>(source.extent.height),
                       i == 0 ? 1.0f : 0.0f, post.bloomThreshold};
        push.p1 = Vec4{post.bloomKnee, 64.0f, 0.0f, 0.0f};
        vkCmdPushConstants(cmd, postLayout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
        colorToSampled(cmd, target.image);
    }

    // Upsample back up, accumulating each level into the next larger one.
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomUpPipeline_);
    for (size_t i = bloomImages_.size() - 1; i > 0; --i) {
        const AllocatedImage& source = bloomImages_[i];
        const AllocatedImage& target = bloomImages_[i - 1];
        transitionImage(cmd, target.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT,
                        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        beginColorPass(cmd, target.view, extent2d(target), VK_ATTACHMENT_LOAD_OP_LOAD);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postLayout_, 0, 1, &bloomUpSets_[i - 1], 0,
                                nullptr);
        PostPush push;
        push.p0 = Vec4{1.0f / static_cast<float>(source.extent.width), 1.0f / static_cast<float>(source.extent.height),
                       post.bloomRadius, 0.0f};
        vkCmdPushConstants(cmd, postLayout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
        colorToSampled(cmd, target.image);
    }
}

void Renderer::recordComposite(VkCommandBuffer cmd, const RenderScene& scene) {
    VkImage swapImage = swapchain_.images()[imageIndex_];
    transitionImage(cmd, swapImage, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_ASPECT_COLOR_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    beginColorPass(cmd, swapchain_.views()[imageIndex_], swapchain_.extent(), VK_ATTACHMENT_LOAD_OP_DONT_CARE);

    const PostSettings& post = scene.post;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compositePipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postLayout_, 0, 1, &compositeSet_, 0, nullptr);
    PostPush push;
    // Levels are summed during upsampling; normalise so intensity 1 ~ one level's energy.
    const float bloom = post.bloom ? post.bloomIntensity / static_cast<float>(kBloomLevels) : 0.0f;
    push.p0 = Vec4{post.exposure, bloom, post.vignette, post.grain};
    push.p1 = Vec4{std::fmod(scene.time, 1000.0f), post.saturation, post.contrast, 0.0f};
    push.p2 = Vec4{post.lift, 0.0f};
    push.p3 = Vec4{post.gain, 0.0f};
    vkCmdPushConstants(cmd, postLayout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    // Left in COLOR_ATTACHMENT_OPTIMAL for the ImGui pass in endFrame().
}

void Renderer::endFrame(const std::function<void(VkCommandBuffer)>& imguiDraw) {
    FrameData& frame = frames_[frameIndex_];
    if (!frameActive_ || !frame.cmd) {
        return;
    }

    if (imguiDraw) {
        // ImGui draws into the swapchain image in COLOR_ATTACHMENT layout after main pass.
        VkImage swapImage = swapchain_.images()[imageIndex_];
        VkImageView swapView = swapchain_.views()[imageIndex_];

        VkRenderingAttachmentInfo colorAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        colorAttachment.imageView = swapView;
        colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

        VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
        rendering.renderArea.extent = swapchain_.extent();
        rendering.layerCount = 1;
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &colorAttachment;
        vkCmdBeginRendering(frame.cmd, &rendering);
        imguiDraw(frame.cmd);
        vkCmdEndRendering(frame.cmd);

        (void)swapImage;
        profiler_.mark(frame.cmd, GpuPass::Ui);
    }

    if (pendingScreenshot_ && !screenshotRecorded_) {
        recordScreenshotCopy(frame.cmd); // also transitions to PRESENT_SRC
    } else {
        transitionImage(frame.cmd, swapchain_.images()[imageIndex_], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                        VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_ASPECT_COLOR_BIT,
                        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                        VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, 0);
    }

    vkEndCommandBuffer(frame.cmd);

    VkCommandBufferSubmitInfo cmdInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
    cmdInfo.commandBuffer = frame.cmd;

    VkSemaphoreSubmitInfo waitInfo{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    waitInfo.semaphore = frame.imageAvailable;
    waitInfo.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

    VkSemaphore renderFinished = renderFinished_[imageIndex_];
    VkSemaphoreSubmitInfo signalInfo{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
    signalInfo.semaphore = renderFinished;
    signalInfo.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;

    VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
    submit.waitSemaphoreInfoCount = 1;
    submit.pWaitSemaphoreInfos = &waitInfo;
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &cmdInfo;
    submit.signalSemaphoreInfoCount = 1;
    submit.pSignalSemaphoreInfos = &signalInfo;

    vkQueueSubmit2(device_.graphicsQueue(), 1, &submit, frame.inFlight);

    const auto presentStart = std::chrono::steady_clock::now();
    const VkResult presentResult = swapchain_.present(device_.graphicsQueue(), imageIndex_, renderFinished);
    stats_.waitMs += msSince(presentStart);
    if (presentResult == VK_ERROR_OUT_OF_DATE_KHR || presentResult == VK_SUBOPTIMAL_KHR) {
        framebufferResized_ = true;
    }

    if (screenshotRecorded_) {
        writeScreenshot();
    }

    frameActive_ = false;
    frameIndex_ = (frameIndex_ + 1) % kFramesInFlight;
}

} // namespace nu
