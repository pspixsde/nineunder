#include "nu/render/renderer.hpp"

#include "nu/assets/texture_loader.hpp"
#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"
#include "nu/platform/filesystem.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <future>
#include <iterator>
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

/// Written by the CPU every frame, read by the GPU.
constexpr VmaAllocationCreateFlags kDynamicBuffer =
    VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

constexpr uint32_t kFirstDrawCapacity = 4096;
constexpr const char* kPipelineCacheFile = "pipeline_cache.bin"; ///< Beside the exe.

[[nodiscard]] float msSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
}

} // namespace

bool RenderToggles::disable(std::string_view names) {
    const std::array<std::pair<std::string_view, bool*>, 7> all{{{"cull", &cull},
                                                                 {"batch", &batch},
                                                                 {"lights", &lights},
                                                                 {"shaders", &shaders},
                                                                 {"shadowcache", &shadowCache},
                                                                 {"prepass", &prepass}, {"lod", &lod}}};
    bool known = true;
    while (!names.empty()) {
        const size_t comma = names.find(',');
        const std::string_view name = names.substr(0, comma);
        names = comma == std::string_view::npos ? std::string_view{} : names.substr(comma + 1);
        const auto it = std::find_if(all.begin(), all.end(), [&](const auto& t) { return t.first == name; });
        if (it != all.end()) {
            *it->second = false;
        } else {
            known = false;
        }
    }
    return known;
}

Renderer::~Renderer() {
    shutdown();
}

void Renderer::init(SDL_Window* window, uint32_t width, uint32_t height, bool vsync, bool validate) {
    extent_ = {width, height};
    device_.init(window, validate);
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
    loadPipelineCache();
    createPipelines();
    savePipelineCache();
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
    if (pipelineCache_) {
        vkDestroyPipelineCache(device_.device(), pipelineCache_, nullptr);
        pipelineCache_ = VK_NULL_HANDLE;
    }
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
    // binding 2: joint palette for skinned draws, 3: draw data per instance, 4: light masks (storage buffers).
    std::array<VkDescriptorSetLayoutBinding, 5> bindings{};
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
    bindings[3] = bindings[2];
    bindings[3].binding = 3;
    bindings[3].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[4] = bindings[2];
    bindings[4].binding = 4;
    bindings[4].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
    layoutInfo.pBindings = bindings.data();
    vkCreateDescriptorSetLayout(device_.device(), &layoutInfo, nullptr, &frameSetLayout_);

    std::array<VkDescriptorPoolSize, 3> poolSizes = {{
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kFramesInFlight},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kFramesInFlight},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3 * kFramesInFlight},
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
            sizeof(Mat4) * kMaxSkinJoints, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_AUTO, kDynamicBuffer);
        frames_[i].drawCapacity = kFirstDrawCapacity;
        frames_[i].drawBuffer = device_.createBuffer(sizeof(DrawData) * kFirstDrawCapacity,
                                                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_AUTO,
                                                     kDynamicBuffer);
        frames_[i].lightBuffer = device_.createBuffer(sizeof(LightClusters::Mask) * LightClusters::kCount,
                                                      VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_AUTO,
                                                      kDynamicBuffer);
    }

    std::array<VkDescriptorSetLayout, kFramesInFlight> layouts{};
    layouts.fill(frameSetLayout_);
    VkDescriptorSetAllocateInfo setAlloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    setAlloc.descriptorPool = descriptorPool_;
    setAlloc.descriptorSetCount = kFramesInFlight;
    setAlloc.pSetLayouts = layouts.data();
    vkAllocateDescriptorSets(device_.device(), &setAlloc, frameSets_.data());

    for (int i = 0; i < kFramesInFlight; ++i) {
        writeFrameBuffer(i, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, frames_[i].frameUbo);
        writeFrameBuffer(i, 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, frames_[i].jointBuffer);
        writeFrameBuffer(i, 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, frames_[i].drawBuffer);
        writeFrameBuffer(i, 4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, frames_[i].lightBuffer);
    }
}

void Renderer::writeFrameBuffer(int frame, uint32_t binding, VkDescriptorType type, const AllocatedBuffer& buffer) {
    const VkDescriptorBufferInfo info{buffer.buffer, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    write.dstSet = frameSets_[static_cast<size_t>(frame)];
    write.dstBinding = binding;
    write.descriptorCount = 1;
    write.descriptorType = type;
    write.pBufferInfo = &info;
    vkUpdateDescriptorSets(device_.device(), 1, &write, 0, nullptr);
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
        device_.destroyBuffer(frame.drawBuffer);
        device_.destroyBuffer(frame.lightBuffer);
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
                                       VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                           VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                       VK_IMAGE_ASPECT_DEPTH_BIT);
    staticShadowImage_ = device_.createImage({kShadowMapSize, kShadowMapSize, 1}, VK_FORMAT_D32_SFLOAT,
                                             VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                                 VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                             VK_IMAGE_ASPECT_DEPTH_BIT);
    staticShadowKey_.reset();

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
    device_.destroyImage(staticShadowImage_);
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
    valeVertModule_ = load("vale.vert.spv");
    valeFragModule_ = load("vale.frag.spv");
    shadowVertModule_ = load("shadow.vert.spv");
    skinnedVertModule_ = load("skinned.vert.spv");
    skinnedShadowVertModule_ = load("skinned_shadow.vert.spv");
    depthVertModule_ = load("depth.vert.spv");
    skinnedDepthVertModule_ = load("skinned_depth.vert.spv");
    postVertModule_ = load("post.vert.spv");
    bloomDownModule_ = load("bloom_down.frag.spv");
    bloomUpModule_ = load("bloom_up.frag.spv");
    compositeModule_ = load("composite.frag.spv");
    aoModule_ = load("ao.frag.spv");
    aoBlurModule_ = load("ao_blur.frag.spv");
    return vertModule_ && fragModule_ && valeVertModule_ && valeFragModule_ && shadowVertModule_ && skinnedVertModule_ && skinnedShadowVertModule_ &&
           depthVertModule_ && skinnedDepthVertModule_ && postVertModule_ && bloomDownModule_ && bloomUpModule_ && compositeModule_ && aoModule_ && aoBlurModule_;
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
            bindings[0].stride = sizeof(Vec3); // GpuMesh::positionBuffer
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
    std::array<VkDynamicState, 4> dynamicStates{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                                                VK_DYNAMIC_STATE_DEPTH_COMPARE_OP, VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE};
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
        dynamic.dynamicStateCount = 2;
        dynamic.pDynamicStates = dynamicStates.data();
    }
    PipelineBase(const PipelineBase&) = delete;
    PipelineBase& operator=(const PipelineBase&) = delete;

    void addDepthDynamicState() { dynamic.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size()); }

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

VkPipeline buildPipeline(VkDevice device, VkPipelineCache cache, const VkGraphicsPipelineCreateInfo& info, const char* what) {
    VkPipeline pipeline = VK_NULL_HANDLE;
    if (vkCreateGraphicsPipelines(device, cache, 1, &info, nullptr, &pipeline) != VK_SUCCESS) {
        throw std::runtime_error(std::string("Failed to create pipeline: ") + what);
    }
    return pipeline;
}

} // namespace

VkPipeline Renderer::createMeshPipeline(BlendMode mode, ShaderClass shader, bool skinned) {
    // kBlendMode, kFlagMask, kFlagSet, kMasked in shaders/mesh.slang.
    const bool masked = mode == BlendMode::Masked;
    const bool vale = shader == ShaderClass::Vale;
    struct Constants {
        int32_t blend;
        uint32_t flagMask;
        uint32_t flagSet;
        VkBool32 masked;
    } constants{masked ? 0 : static_cast<int32_t>(mode), 0xFFFFFFFFu, 0u, masked ? VK_TRUE : VK_FALSE};
    constexpr auto kTextures = static_cast<uint32_t>(kMapBaseColor) | static_cast<uint32_t>(kMapNormal);
    switch (shader) {
    case ShaderClass::Plain: constants.flagMask = kTextures; break;
    case ShaderClass::Surface: constants.flagMask = kTextures, constants.flagSet = static_cast<uint32_t>(kMapSurface); break;
    case ShaderClass::Molten: constants.flagMask = kTextures, constants.flagSet = static_cast<uint32_t>(kMapMolten); break;
    case ShaderClass::Flesh: constants.flagMask = kTextures, constants.flagSet = static_cast<uint32_t>(kMapFlesh); break;
    case ShaderClass::Sky: constants.flagMask = 0u, constants.flagSet = static_cast<uint32_t>(kMapSky); break;
    case ShaderClass::Mist: constants.flagMask = 0u, constants.flagSet = static_cast<uint32_t>(kMapMist); break;
    case ShaderClass::Vale:
    case ShaderClass::Any:
    case ShaderClass::Count: break;
    }
    const std::array<VkSpecializationMapEntry, 4> entries{{
        {0, offsetof(Constants, blend), sizeof(int32_t)},
        {1, offsetof(Constants, flagMask), sizeof(uint32_t)},
        {2, offsetof(Constants, flagSet), sizeof(uint32_t)},
        {3, offsetof(Constants, masked), sizeof(VkBool32)},
    }};
    VkSpecializationInfo spec{static_cast<uint32_t>(entries.size()), entries.data(), sizeof(constants), &constants};
    const std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
        shaderStage(VK_SHADER_STAGE_VERTEX_BIT, vale ? valeVertModule_ : skinned ? skinnedVertModule_ : vertModule_),
        shaderStage(VK_SHADER_STAGE_FRAGMENT_BIT, vale ? valeFragModule_ : fragModule_, &spec),
    };
    MeshVertexInput vertexInput(skinned);
    PipelineBase base;
    base.setColorFormat(kHdrFormat);
    base.rendering.depthAttachmentFormat = depthImage_.format;
    base.msaa.rasterizationSamples = sceneSamples_;
    base.depth.depthTestEnable = VK_TRUE;
    base.depth.depthCompareOp = VK_COMPARE_OP_LESS;
    base.depth.depthWriteEnable = mode == BlendMode::Opaque || masked ? VK_TRUE : VK_FALSE;
    if (vale) {
        base.raster.cullMode = VK_CULL_MODE_NONE; // blades of grass have no back
    }
    base.addDepthDynamicState(); // depends on whether a depth pre-pass ran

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
    return buildPipeline(device_.device(), pipelineCache_, base.info(stages.data(), 2, &vertexInput.state, pipelineLayout_),
                         "mesh");
}

VkPipeline Renderer::createDepthPipeline(bool skinned) {
    const VkPipelineShaderStageCreateInfo stage =
        shaderStage(VK_SHADER_STAGE_VERTEX_BIT, skinned ? skinnedDepthVertModule_ : depthVertModule_);
    MeshVertexInput vertexInput(skinned, true);
    PipelineBase base;
    base.rendering.depthAttachmentFormat = depthImage_.format;
    base.setColorFormat(kHdrFormat); // same render pass as the colour draws
    base.blendAttachment.colorWriteMask = 0;
    base.msaa.rasterizationSamples = sceneSamples_;
    base.depth.depthTestEnable = VK_TRUE;
    base.depth.depthWriteEnable = VK_TRUE;
    base.depth.depthCompareOp = VK_COMPARE_OP_LESS;
    return buildPipeline(device_.device(), pipelineCache_, base.info(&stage, 1, &vertexInput.state, pipelineLayout_), "depth");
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
    return buildPipeline(device_.device(), pipelineCache_, base.info(&stage, 1, &vertexInput.state, pipelineLayout_), "shadow");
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
    return buildPipeline(device_.device(), pipelineCache_, base.info(stages.data(), 2, &noVertices, postLayout_), "post");
}

void Renderer::loadPipelineCache() {
    // The driver checks the header itself and ignores a file from another driver or card.
    std::vector<char> data;
    if (std::ifstream in(Paths::exeDir() / kPipelineCacheFile, std::ios::binary); in) {
        data.assign(std::istreambuf_iterator<char>(in), {});
    }
    VkPipelineCacheCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    info.initialDataSize = data.size();
    info.pInitialData = data.empty() ? nullptr : data.data();
    if (vkCreatePipelineCache(device_.device(), &info, nullptr, &pipelineCache_) != VK_SUCCESS) {
        info.initialDataSize = 0;
        info.pInitialData = nullptr;
        vkCreatePipelineCache(device_.device(), &info, nullptr, &pipelineCache_);
    }
    pipelineCacheSize_ = data.size();
}

void Renderer::savePipelineCache() {
    size_t size = 0;
    if (!pipelineCache_ || vkGetPipelineCacheData(device_.device(), pipelineCache_, &size, nullptr) != VK_SUCCESS ||
        size == pipelineCacheSize_) { // nothing new in it
        return;
    }
    std::vector<char> data(size);
    if (vkGetPipelineCacheData(device_.device(), pipelineCache_, &size, data.data()) != VK_SUCCESS) {
        return;
    }
    std::ofstream out(Paths::exeDir() / kPipelineCacheFile, std::ios::binary | std::ios::trunc);
    if (!out.write(data.data(), static_cast<std::streamsize>(size))) {
        NU_LOG_WARN("Pipeline cache not saved: the next start compiles the shaders again");
        return;
    }
    pipelineCacheSize_ = size;
}

void Renderer::createPipelines() {
    std::array<VkDescriptorSetLayout, 2> setLayouts = {frameSetLayout_, materialSetLayout_};
    VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    layoutInfo.setLayoutCount = static_cast<uint32_t>(setLayouts.size());
    layoutInfo.pSetLayouts = setLayouts.data();
    vkCreatePipelineLayout(device_.device(), &layoutInfo, nullptr, &pipelineLayout_);

    // Compiling the big shaders takes seconds, so every pipeline is built on a thread of its own.
    std::vector<std::future<void>> jobs;
    const auto build = [&jobs](VkPipeline& out, auto create) {
        jobs.push_back(std::async(std::launch::async, [&out, create] { out = create(); }));
    };
    const auto make = [&](BlendMode blend, ShaderClass shader, bool skinned) {
        build(meshPipelines_[static_cast<size_t>(blend)][static_cast<size_t>(shader)][skinned ? 1 : 0],
              [=, this] { return createMeshPipeline(blend, shader, skinned); });
    };
    for (const bool skinned : {false, true}) {
        for (const BlendMode blend : {BlendMode::Opaque, BlendMode::Alpha, BlendMode::Additive, BlendMode::Masked}) {
            make(blend, ShaderClass::Any, skinned);
        }
        for (const ShaderClass shader : {ShaderClass::Plain, ShaderClass::Surface, ShaderClass::Molten}) {
            make(BlendMode::Opaque, shader, skinned);
        }
        build(depthPipelines_[skinned ? 1 : 0], [=, this] { return createDepthPipeline(skinned); });
        build(shadowPipelines_[skinned ? 1 : 0], [=, this] { return createShadowPipeline(skinned); });
    }
    make(BlendMode::Opaque, ShaderClass::Sky, false);
    make(BlendMode::Opaque, ShaderClass::Flesh, false);
    make(BlendMode::Alpha, ShaderClass::Mist, false);
    make(BlendMode::Masked, ShaderClass::Plain, false);
    make(BlendMode::Masked, ShaderClass::Surface, false);
    make(BlendMode::Masked, ShaderClass::Vale, false);
    const auto post = [&](VkPipeline& out, VkShaderModule frag, VkFormat format, bool additive) {
        build(out, [=, this] { return createFullscreenPipeline(frag, format, additive); });
    };
    post(bloomDownPipeline_, bloomDownModule_, kHdrFormat, false);
    post(bloomUpPipeline_, bloomUpModule_, kHdrFormat, true);
    post(compositePipeline_, compositeModule_, swapchain_.format(), false);
    post(aoPipeline_, aoModule_, kAoFormat, false);
    post(aoBlurPipeline_, aoBlurModule_, kAoFormat, false);
    for (std::future<void>& job : jobs) {
        job.get();
    }
}

void Renderer::destroyPipelines() {
    const auto destroy = [this](VkPipeline& pipeline) {
        if (pipeline) {
            vkDestroyPipeline(device_.device(), pipeline, nullptr);
            pipeline = VK_NULL_HANDLE;
        }
    };
    for (auto& byShader : meshPipelines_) {
        for (auto& bySkin : byShader) {
            std::for_each(bySkin.begin(), bySkin.end(), destroy);
        }
    }
    std::for_each(depthPipelines_.begin(), depthPipelines_.end(), destroy);
    std::for_each(shadowPipelines_.begin(), shadowPipelines_.end(), destroy);
    for (VkPipeline* pipeline :
         {&bloomDownPipeline_, &bloomUpPipeline_, &compositePipeline_, &aoPipeline_, &aoBlurPipeline_}) {
        destroy(*pipeline);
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

    const auto listStart = std::chrono::steady_clock::now();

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
    constants.ambientColor = Vec4{scene.ambientColor, static_cast<float>(uploadLights(camera, scene, constants))};
    constants.ambientGround = Vec4{scene.ambientGroundColor, 0.0f};
    constants.shadowParams = Vec4{1.0f / static_cast<float>(kShadowMapSize), scene.shadow.depthBias,
                                  scene.shadow.normalOffset, 0.0f};
    constants.fillDir = Vec4{glm::normalize(scene.fillDir), 0.0f};
    constants.fillColor = Vec4{scene.fillColor, 0.0f};
    constants.skyGlow = Vec4{scene.skyGlow, scene.skyClouds};
    writeBurnMarks(scene, constants);
    const size_t openings = std::min(scene.veil.openings.size(), static_cast<size_t>(kMaxVeilOpenings));
    constants.veil = Vec4{scene.veil.left, scene.veil.planeZ, static_cast<float>(openings), 0.0f};
    constants.veilProj = Vec4{1.0f / camera.projection()[0][0], 1.0f / camera.projection()[1][1],
                              2.0f / static_cast<float>(hdrImage_.extent.width), 2.0f / static_cast<float>(hdrImage_.extent.height)};
    constants.veilSource = Vec4{scene.veil.source, 0.0f};
    constants.veilFeet = Vec4{scene.veil.feet, scene.veil.feetRadius};
    std::copy_n(scene.veil.openings.begin(), openings, constants.veilOpenings);
    std::memcpy(frame.frameUbo.info.pMappedData, &constants, sizeof(constants));
    uploadSkinPalettes(scene);

    DrawList::View view;
    view.viewProj = constants.viewProj;
    view.eye = camera.position();
    view.lightViewProj = constants.lightViewProj;
    view.shadowMapSize = kShadowMapSize;
    view.pixelsPerMetre = std::abs(camera.projection()[1][1]) * 0.5f * static_cast<float>(hdrImage_.extent.height);
    view.shadowTexel = 2.0f * radius / static_cast<float>(kShadowMapSize);
    view.cull = toggles_.cull;
    view.batch = toggles_.batch;
    view.specialize = toggles_.shaders;
    view.prepass = toggles_.prepass;
    view.lod = toggles_.lod;
    drawList_.build(scene, skinOffsets_, view);
    uploadDraws();

    stats_.drawItems = static_cast<uint32_t>(scene.draws.size());
    stats_.listMs = msSince(listStart);
    const auto recordStart = std::chrono::steady_clock::now();
    vkCmdBindDescriptorSets(frame.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 0, 1,
                            &frameSets_[frameIndex_], 0, nullptr);
    recordShadowPass(frame.cmd);
    profiler_.mark(frame.cmd, GpuPass::Shadow);
    recordMainPass(frame.cmd, scene);
    profiler_.mark(frame.cmd, GpuPass::Blended);
    recordAo(frame.cmd, camera, scene);
    profiler_.mark(frame.cmd, GpuPass::Ao);
    recordBloom(frame.cmd, scene.post);
    profiler_.mark(frame.cmd, GpuPass::Bloom);
    recordComposite(frame.cmd, scene);
    profiler_.mark(frame.cmd, GpuPass::Composite);
    stats_.recordMs = msSince(recordStart);
    sceneDone_ = std::chrono::steady_clock::now();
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

void Renderer::uploadDraws() {
    FrameData& frame = frames_[frameIndex_];
    const std::vector<DrawData>& data = drawList_.data();
    if (data.size() > frame.drawCapacity) {
        // Only this frame uses the buffer and set, and its fence has signalled.
        device_.destroyBuffer(frame.drawBuffer);
        frame.drawCapacity = std::bit_ceil(static_cast<uint32_t>(data.size()));
        frame.drawBuffer = device_.createBuffer(sizeof(DrawData) * frame.drawCapacity,
                                                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_AUTO,
                                                kDynamicBuffer);
        writeFrameBuffer(static_cast<int>(frameIndex_), 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, frame.drawBuffer);
    }
    std::memcpy(frame.drawBuffer.info.pMappedData, data.data(), sizeof(DrawData) * data.size());
}

void Renderer::writeBurnMarks(const RenderScene& scene, FrameConstants& constants) {
    const size_t spots = std::min(scene.hotSpots.size(), static_cast<size_t>(kMaxHotSpots));
    std::copy_n(scene.hotSpots.begin(), spots, constants.hotSpots);
    constants.hotSpotInfo.x = static_cast<float>(spots);
    const size_t count = std::min(scene.burns.size(), static_cast<size_t>(kMaxBurnMarks));
    const size_t skip = scene.burns.size() - count;
    for (size_t first = 0; first < count; first += kBurnGroupSize) {
        const size_t last = std::min(first + kBurnGroupSize, count);
        Vec3 lo{1.0e9f};
        Vec3 hi{-1.0e9f};
        for (size_t i = first; i < last; ++i) {
            const BurnMark& m = scene.burns[skip + i];
            constants.burnMarks[i] = {Vec4{m.from, std::max(m.halfWidth, 0.01f)}, Vec4{m.to, m.seed},
                                      Vec4{m.heat.x, m.heat.y, m.charring.x, m.charring.y}};
            const Vec3 reach{m.halfWidth * kBurnReach};
            lo = glm::min(lo, glm::min(m.from, m.to) - reach);
            hi = glm::max(hi, glm::max(m.from, m.to) + reach);
        }
        constants.burnGroups[first / kBurnGroupSize] = Vec4{(lo + hi) * 0.5f, glm::length(hi - lo) * 0.5f};
    }
    constants.burnInfo.x = static_cast<float>((count + kBurnGroupSize - 1) / kBurnGroupSize);
}

uint32_t Renderer::uploadLights(const Camera& camera, const RenderScene& scene, FrameConstants& constants) {
    const Frustum frustum(camera.viewProjection());
    uint32_t count = 0;
    for (const PointLight& light : scene.pointLights) {
        const float radius = std::max(light.radius, 0.01f);
        // A light out of view lights nothing in view, so it shouldn't take one of the slots.
        if (count == kMaxPointLights ||
            (toggles_.cull && !frustum.intersects({light.position - radius, light.position + radius}))) {
            continue;
        }
        constants.pointLights[count].posRadius = Vec4{light.position, radius};
        constants.pointLights[count].colorIntensity = Vec4{light.color, light.intensity};
        ++count;
    }
    if (toggles_.lights) {
        lightClusters_.build({constants.pointLights, count}, camera.view(), camera.projection());
    } else {
        lightClusters_.fill(count);
    }
    constants.clusterParams = LightClusters::params(static_cast<float>(hdrImage_.extent.width),
                                                    static_cast<float>(hdrImage_.extent.height));
    std::memcpy(frames_[frameIndex_].lightBuffer.info.pMappedData, lightClusters_.masks().data(),
                sizeof(LightClusters::Mask) * lightClusters_.masks().size());
    return count;
}

void Renderer::drawBatches(VkCommandBuffer cmd, const std::vector<DrawBatch>& batches, MeshPass pass) {
    VkPipeline boundPipeline = VK_NULL_HANDLE;
    VkDescriptorSet boundMaterial = VK_NULL_HANDLE;
    const GpuMesh* boundMesh = nullptr;
    for (const DrawBatch& batch : batches) {
        const size_t skinned = batch.skinned ? 1 : 0;
        const bool sky = batch.shader == ShaderClass::Sky;
        const VkPipeline pipeline =
            pass == MeshPass::Shadow  ? shadowPipelines_[skinned]
            : pass == MeshPass::Depth ? depthPipelines_[skinned]
                                      : meshPipelines_[static_cast<size_t>(batch.blend)]
                                                      [static_cast<size_t>(batch.shader)][skinned];
        if (pipeline != boundPipeline) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            boundPipeline = pipeline;
            if (pass == MeshPass::Color) {
                const bool depthDone = toggles_.prepass && batch.blend == BlendMode::Opaque && !sky;
                vkCmdSetDepthCompareOp(cmd, depthDone ? VK_COMPARE_OP_EQUAL : VK_COMPARE_OP_LESS);
                vkCmdSetDepthWriteEnable(
                    cmd, (batch.blend == BlendMode::Opaque || batch.blend == BlendMode::Masked) && !depthDone);
            }
        }
        if (pass == MeshPass::Color) {
            const VkDescriptorSet material = batch.materialSet ? batch.materialSet : defaultMaterialSet_;
            if (material != boundMaterial) {
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, 1, 1, &material, 0,
                                        nullptr);
                boundMaterial = material;
            }
        }
        if (batch.mesh != boundMesh) {
            const bool color = pass == MeshPass::Color;
            const std::array<VkBuffer, 2> buffers = {
                color ? batch.mesh->vertexBuffer.buffer : batch.mesh->positionBuffer.buffer,
                batch.mesh->skinBuffer.buffer};
            const std::array<VkDeviceSize, 2> offsets = {0, 0};
            vkCmdBindVertexBuffers(cmd, 0, batch.mesh->skinned() ? 2u : 1u, buffers.data(), offsets.data());
            vkCmdBindIndexBuffer(cmd, color ? batch.mesh->indexBuffer.buffer : batch.mesh->depthIndexBuffer.buffer, 0,
                                 VK_INDEX_TYPE_UINT32);
            boundMesh = batch.mesh;
        }
        vkCmdDrawIndexed(cmd, batch.indexCount, batch.instanceCount, batch.firstIndex, 0, batch.firstInstance);
        const uint64_t triangles = static_cast<uint64_t>(batch.indexCount / 3) * batch.instanceCount;
        if (pass == MeshPass::Shadow) {
            ++stats_.shadowDrawCalls;
            stats_.shadowTriangles += triangles;
        } else if (pass == MeshPass::Color) {
            ++stats_.drawCalls;
            stats_.triangles += triangles;
        }
    }
}

void Renderer::beginShadowRendering(VkCommandBuffer cmd, const AllocatedImage& target, VkAttachmentLoadOp load) {
    VkRenderingAttachmentInfo depthAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depthAttachment.imageView = target.view;
    depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depthAttachment.loadOp = load;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depthAttachment.clearValue.depthStencil = {1.0f, 0};

    VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
    rendering.renderArea.extent = {kShadowMapSize, kShadowMapSize};
    rendering.layerCount = 1;
    rendering.pDepthAttachment = &depthAttachment;
    vkCmdBeginRendering(cmd, &rendering);

    constexpr auto kSize = static_cast<float>(kShadowMapSize);
    const VkViewport viewport{0.0f, 0.0f, kSize, kSize, 0.0f, 1.0f};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    const VkRect2D scissor{{0, 0}, {kShadowMapSize, kShadowMapSize}};
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

void Renderer::recordShadowPass(VkCommandBuffer cmd) {
    // The static casters are drawn once into an image of their own. Each frame the map only gets back, from
    // there, the patches that last frame's moving casters drew over; then this frame's are drawn on top.
    // Depth keeps the nearest surface whatever the order, so the map equals one drawn from scratch.
    constexpr VkPipelineStageFlags2 kDepthStages =
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    constexpr VkAccessFlags2 kDepthAccess =
        VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;

    const bool first = !staticShadowKey_;
    if (first || *staticShadowKey_ != drawList_.staticSignature() || !toggles_.shadowCache) {
        transitionImage(cmd, staticShadowImage_.image, VK_IMAGE_LAYOUT_UNDEFINED,
                        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT,
                        VK_PIPELINE_STAGE_2_COPY_BIT, 0, kDepthStages, kDepthAccess);
        beginShadowRendering(cmd, staticShadowImage_, VK_ATTACHMENT_LOAD_OP_CLEAR);
        drawBatches(cmd, drawList_.staticShadows(), MeshPass::Shadow);
        vkCmdEndRendering(cmd);
        transitionImage(cmd, staticShadowImage_.image, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT, kDepthStages,
                        VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                        VK_ACCESS_2_TRANSFER_READ_BIT);
        staticShadowKey_ = drawList_.staticSignature();
        constexpr auto kSize = static_cast<int32_t>(kShadowMapSize);
        dirtyShadowRects_ = {{0, 0, kSize, kSize}};
    }

    transitionImage(cmd, shadowImage_.image,
                    first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT,
                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0, VK_PIPELINE_STAGE_2_COPY_BIT,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT);
    if (!dirtyShadowRects_.empty()) {
        std::vector<VkImageCopy> regions;
        regions.reserve(dirtyShadowRects_.size());
        for (const ShadowRect& r : dirtyShadowRects_) {
            VkImageCopy region{};
            region.srcSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
            region.dstSubresource = region.srcSubresource;
            region.srcOffset = region.dstOffset = {r.x0, r.y0, 0};
            region.extent = {static_cast<uint32_t>(r.x1 - r.x0), static_cast<uint32_t>(r.y1 - r.y0), 1};
            regions.push_back(region);
        }
        vkCmdCopyImage(cmd, staticShadowImage_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, shadowImage_.image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(regions.size()), regions.data());
    }
    transitionImage(cmd, shadowImage_.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT, kDepthStages, kDepthAccess);

    beginShadowRendering(cmd, shadowImage_, VK_ATTACHMENT_LOAD_OP_LOAD);
    drawBatches(cmd, drawList_.movingShadows(), MeshPass::Shadow);
    vkCmdEndRendering(cmd);
    dirtyShadowRects_ = drawList_.movingRects();

    transitionImage(cmd, shadowImage_.image, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT, kDepthStages,
                    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                    VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void Renderer::recordMainPass(VkCommandBuffer cmd, const RenderScene& scene) {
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

    if (toggles_.prepass) {
        drawBatches(cmd, drawList_.depth(), MeshPass::Depth);
        profiler_.mark(cmd, GpuPass::Depth);
    }
    drawBatches(cmd, drawList_.opaque(), MeshPass::Color);
    profiler_.mark(cmd, GpuPass::Opaque);
    drawBatches(cmd, drawList_.blended(), MeshPass::Color);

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

void Renderer::endFrame(const std::function<void(VkCommandBuffer)>& prepareUi,
                        const std::function<void(VkCommandBuffer)>& drawUi) {
    FrameData& frame = frames_[frameIndex_];
    if (!frameActive_ || !frame.cmd) {
        return;
    }

    if (prepareUi) {
        prepareUi(frame.cmd);
    }
    if (drawUi) {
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
        drawUi(frame.cmd);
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
    stats_.uiMs = msSince(sceneDone_);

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
