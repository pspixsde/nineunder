#pragma once

#include "nu/render/camera.hpp"
#include "nu/render/draw_list.hpp"
#include "nu/render/gpu_profiler.hpp"
#include "nu/render/light_clusters.hpp"
#include "nu/render/material.hpp"
#include "nu/render/mesh.hpp"
#include "nu/render/render_scene.hpp"
#include "nu/render/shader.hpp"
#include "nu/render/swapchain.hpp"
#include "nu/render/vulkan_device.hpp"

#include <array>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

struct SDL_Window;

namespace nu {

/// Techniques that change what a frame costs but never how it looks, so each can be switched off to measure
/// it or to check the picture against (`--render-off cull,lights,...`).
struct RenderToggles {
    bool cull = true;        ///< Skip what is out of view, or out of the light's.
    bool batch = true;       ///< One draw call for equal meshes.
    bool lights = true;      ///< Per-cluster light lists (LightClusters).
    bool shaders = true;     ///< Pipelines per ShaderClass.
    bool shadowCache = true; ///< Keep the shadows of static casters.
    bool prepass = true;     ///< Depth first, then shade only the visible surface.
    bool lod = true;         ///< Fewer triangles for what is far away.

    /// Switches off every name in a comma-separated list; false if one is unknown.
    bool disable(std::string_view names);
};

class Renderer {
public:
    static constexpr int kFramesInFlight = 2;
    /// Joint matrices per frame shared by every skinned draw (64 B each).
    static constexpr uint32_t kMaxSkinJoints = 4096;

    Renderer() = default;
    ~Renderer();

    void init(SDL_Window* window, uint32_t width, uint32_t height, bool vsync = true, bool validate = false);
    void shutdown();
    void resize(uint32_t width, uint32_t height);
    /// Block until the GPU finishes all submitted work (safe to destroy GPU resources).
    void waitIdle();

    /// Blocks until the GPU is ready for another frame. Call before reading input and the clock: they are
    /// then as fresh as possible, and frame times follow the GPU's steady pace.
    void waitForFrame();
    void beginFrame();
    void drawScene(const Camera& camera, const RenderScene& scene);
    /// `prepareUi` may record uploads; `drawUi` draws over the finished picture.
    void endFrame(const std::function<void(VkCommandBuffer)>& prepareUi = {},
                  const std::function<void(VkCommandBuffer)>& drawUi = {});

    [[nodiscard]] VulkanDevice& device() { return device_; }
    [[nodiscard]] MeshFactory& meshes() { return *meshFactory_; }
    [[nodiscard]] ShaderCache& shaders() { return shaders_; }
    [[nodiscard]] VkDescriptorSetLayout materialSetLayout() const { return materialSetLayout_; }
    [[nodiscard]] VkDescriptorPool materialDescriptorPool() const { return materialDescriptorPool_; }
    [[nodiscard]] VkSampler materialSampler() const { return materialSampler_; }
    [[nodiscard]] VkDescriptorSet defaultMaterialSet() const { return defaultMaterialSet_; }
    [[nodiscard]] VkCommandBuffer currentCmd() const { return frames_[frameIndex_].cmd; }

    /// Allocate a set=1 descriptor for baseColor/normal/ORM/emissive image views.
    [[nodiscard]] VkDescriptorSet createMaterialSet(VkImageView baseColor, VkImageView normal, VkImageView orm,
                                                    VkImageView emissive);
    [[nodiscard]] float aspect() const {
        return extent_.height > 0 ? static_cast<float>(extent_.width) / static_cast<float>(extent_.height) : 1.0f;
    }
    [[nodiscard]] bool ready() const { return ready_; }
    [[nodiscard]] const FrameStats& stats() const { return stats_; }
    [[nodiscard]] RenderToggles& toggles() { return toggles_; }

    /// Capture the next presented frame (scene + UI) to a PNG at `path`.
    void requestScreenshot(std::filesystem::path path);
    [[nodiscard]] bool screenshotPending() const { return pendingScreenshot_.has_value(); }

    /// For ImGui Vulkan init.
    [[nodiscard]] VkRenderPass imguiCompatFormat() const { return VK_NULL_HANDLE; } // dynamic rendering
    [[nodiscard]] VkFormat swapchainFormat() const { return swapchain_.format(); }
    [[nodiscard]] VkFormat depthFormat() const { return depthImage_.format; }
    [[nodiscard]] uint32_t imageCount() const { return static_cast<uint32_t>(swapchain_.images().size()); }

private:
    struct FrameData {
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkSemaphore imageAvailable = VK_NULL_HANDLE;
        VkFence inFlight = VK_NULL_HANDLE;
        AllocatedBuffer frameUbo{};
        AllocatedBuffer jointBuffer{}; ///< kMaxSkinJoints Mat4, set 0 binding 2.
        AllocatedBuffer drawBuffer{};  ///< DrawData per instance, set 0 binding 3. Grows.
        uint32_t drawCapacity = 0;
        AllocatedBuffer lightBuffer{}; ///< LightClusters masks, set 0 binding 4.
    };

    void loadPipelineCache();
    void savePipelineCache();
    void createPipelines();
    void destroyPipelines();
    void createDepth();
    void destroyDepth();
    void createFrameResources();
    void destroyFrameResources();
    void writeFrameBuffer(int frame, uint32_t binding, VkDescriptorType type, const AllocatedBuffer& buffer);
    void createSwapchainSync();
    void destroySwapchainSync();
    void createMaterialResources();
    void destroyMaterialResources();
    void createShadowResources();
    void destroyShadowResources();
    void createPostResources();
    void destroyPostResources();
    void createTargets();
    void destroyTargets();
    void writePostDescriptors();
    bool ensureShaders();
    VkPipeline createMeshPipeline(BlendMode mode, ShaderClass shader, bool skinned);
    VkPipeline createDepthPipeline(bool skinned);
    VkPipeline createShadowPipeline(bool skinned = false);
    /// Copies this frame's skin palettes into the joint buffer; fills skinOffsets_ per draw.
    void uploadSkinPalettes(const RenderScene& scene);
    /// Copies this frame's per-instance data to the GPU.
    void uploadDraws();
    static void writeBurnMarks(const RenderScene& scene, FrameConstants& constants);
    /// Fills the light part of the constants and the cluster masks; returns the light count.
    uint32_t uploadLights(const Camera& camera, const RenderScene& scene, FrameConstants& constants);
    enum class MeshPass : uint8_t { Shadow, Depth, Color };
    void drawBatches(VkCommandBuffer cmd, const std::vector<DrawBatch>& batches, MeshPass pass);
    VkPipeline createFullscreenPipeline(VkShaderModule frag, VkFormat format, bool additive);
    void recordShadowPass(VkCommandBuffer cmd);
    void beginShadowRendering(VkCommandBuffer cmd, const AllocatedImage& target, VkAttachmentLoadOp load);
    void recordMainPass(VkCommandBuffer cmd, const RenderScene& scene);
    void recordAo(VkCommandBuffer cmd, const Camera& camera, const RenderScene& scene);
    void recordBloom(VkCommandBuffer cmd, const PostSettings& post);
    void recordComposite(VkCommandBuffer cmd, const RenderScene& scene);
    void recordScreenshotCopy(VkCommandBuffer cmd);
    void writeScreenshot();

    VulkanDevice device_;
    Swapchain swapchain_;
    ShaderCache shaders_;
    std::unique_ptr<MeshFactory> meshFactory_;
    GpuProfiler profiler_;
    FrameStats stats_{};
    std::chrono::steady_clock::time_point sceneDone_{};

    VkPipelineCache pipelineCache_ = VK_NULL_HANDLE; ///< Kept in a file: compiled shaders of earlier starts.
    size_t pipelineCacheSize_ = 0;                   ///< Of the file.
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout frameSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout materialSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkDescriptorPool materialDescriptorPool_ = VK_NULL_HANDLE;
    VkSampler materialSampler_ = VK_NULL_HANDLE;
    VkDescriptorSet defaultMaterialSet_ = VK_NULL_HANDLE;
    AllocatedImage defaultWhite_{};
    AllocatedImage defaultNormal_{};
    AllocatedImage defaultOrm_{};
    AllocatedImage defaultEmissive_{};
    std::array<VkDescriptorSet, kFramesInFlight> frameSets_{};

    AllocatedImage depthImage_{};    ///< Multisampled (sceneSamples_).
    AllocatedImage hdrMsaaImage_{};  ///< Multisampled colour, resolved into hdrImage_.
    AllocatedImage depthResolved_{}; ///< Single-sample depth, read by the AO pass.
    VkSampleCountFlagBits sceneSamples_ = VK_SAMPLE_COUNT_1_BIT;
    VkExtent2D extent_{};
    std::array<FrameData, kFramesInFlight> frames_{};
    /// One render-finished semaphore per swapchain image (present may still hold it).
    std::vector<VkSemaphore> renderFinished_;
    uint32_t frameIndex_ = 0;
    uint32_t imageIndex_ = 0;
    bool ready_ = false;
    bool framebufferResized_ = false;
    bool frameActive_ = false;

    std::optional<std::filesystem::path> pendingScreenshot_;
    AllocatedBuffer screenshotBuffer_{};
    VkExtent2D screenshotExtent_{};
    bool screenshotRecorded_ = false;

    VkShaderModule vertModule_ = VK_NULL_HANDLE;
    VkShaderModule fragModule_ = VK_NULL_HANDLE;
    VkShaderModule valeVertModule_ = VK_NULL_HANDLE;
    VkShaderModule valeFragModule_ = VK_NULL_HANDLE;
    VkShaderModule shadowVertModule_ = VK_NULL_HANDLE;
    VkShaderModule skinnedVertModule_ = VK_NULL_HANDLE;
    VkShaderModule skinnedShadowVertModule_ = VK_NULL_HANDLE;
    VkShaderModule depthVertModule_ = VK_NULL_HANDLE;
    VkShaderModule skinnedDepthVertModule_ = VK_NULL_HANDLE;
    VkShaderModule postVertModule_ = VK_NULL_HANDLE;
    VkShaderModule bloomDownModule_ = VK_NULL_HANDLE;
    VkShaderModule bloomUpModule_ = VK_NULL_HANDLE;
    VkShaderModule compositeModule_ = VK_NULL_HANDLE;
    VkShaderModule aoModule_ = VK_NULL_HANDLE;
    VkShaderModule aoBlurModule_ = VK_NULL_HANDLE;

    // Scene pipelines (HDR target) + shadow.
    /// [blend mode][shader class][skinned]; combinations DrawList::classify never returns stay null.
    std::array<std::array<std::array<VkPipeline, 2>, static_cast<size_t>(ShaderClass::Count)>, 4> meshPipelines_{};
    std::array<VkPipeline, 2> depthPipelines_{};  ///< [skinned], depth pre-pass.
    std::array<VkPipeline, 2> shadowPipelines_{}; ///< [skinned]
    RenderToggles toggles_{};
    DrawList drawList_;
    LightClusters lightClusters_;
    /// Per draw (index into RenderScene::draws): joint offset, or -1 for a static draw.
    std::vector<int32_t> skinOffsets_;
    bool skinOverflowWarned_ = false;

    static constexpr VkFormat kHdrFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
    static constexpr uint32_t kShadowMapSize = 4096;
    static constexpr VkFormat kAoFormat = VK_FORMAT_R8_UNORM;
    static constexpr int kBloomLevels = 5;

    AllocatedImage hdrImage_{};
    std::array<AllocatedImage, kBloomLevels> bloomImages_{};
    std::array<AllocatedImage, 2> aoImages_{}; ///< Half size: raw occlusion, then blurred.
    AllocatedImage shadowImage_{};       ///< What the scene samples.
    AllocatedImage staticShadowImage_{}; ///< Only the static casters; patches the one above.
    std::optional<uint64_t> staticShadowKey_{}; ///< DrawList::staticSignature() it was drawn for.
    std::vector<ShadowRect> dirtyShadowRects_{}; ///< Where shadowImage_ differs from staticShadowImage_.
    VkSampler shadowSampler_ = VK_NULL_HANDLE;

    // Post (bloom + composite): set 0 = {source, bloom} combined samplers.
    VkSampler postSampler_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout postSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool postPool_ = VK_NULL_HANDLE;
    VkPipelineLayout postLayout_ = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, kBloomLevels> bloomDownSets_{};
    std::array<VkDescriptorSet, kBloomLevels> bloomUpSets_{}; // [i] reads level i+1 (last unused)
    VkDescriptorSet compositeSet_ = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, 2> aoSets_{}; ///< Occlusion (reads depth), blur (reads occlusion + depth).
    VkPipeline aoPipeline_ = VK_NULL_HANDLE;
    VkPipeline aoBlurPipeline_ = VK_NULL_HANDLE;
    VkPipeline bloomDownPipeline_ = VK_NULL_HANDLE;
    VkPipeline bloomUpPipeline_ = VK_NULL_HANDLE;
    VkPipeline compositePipeline_ = VK_NULL_HANDLE;
};

} // namespace nu
