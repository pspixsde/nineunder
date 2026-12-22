#pragma once

#include "nu/render/camera.hpp"
#include "nu/render/gpu_profiler.hpp"
#include "nu/render/material.hpp"
#include "nu/render/mesh.hpp"
#include "nu/render/shader.hpp"
#include "nu/render/swapchain.hpp"
#include "nu/render/vulkan_device.hpp"

#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

struct SDL_Window;

namespace nu {

enum class BlendMode : uint8_t {
    Opaque,   ///< Depth write, lit.
    Alpha,    ///< Depth test only, lit, blended by baseColor.a; sorted back-to-front.
    Additive, ///< Depth test only, unlit glow (albedo + emissive) * alpha; sorted back-to-front.
};

struct DrawItem {
    const GpuMesh* mesh = nullptr;
    Mat4 transform{1.0f};
    MaterialGpu material{};
    /// Optional material texture set (set=1). Null uses the renderer default (white/flat).
    VkDescriptorSet materialSet = VK_NULL_HANDLE;
    BlendMode blend = BlendMode::Opaque;
    /// Opaque draws only: render into the directional shadow map.
    bool castShadow = true;
    /// Skinned meshes: one matrix per joint (global * inverseBind), alive until drawScene returns.
    /// Empty = draw the mesh in its bind pose with the static pipeline.
    std::span<const Mat4> skinPalette{};
};

struct PointLight {
    Vec3 position{0.0f};
    float radius = 6.0f; ///< Light reaches zero at this distance.
    Vec3 color{1.0f};
    float intensity = 4.0f;
};

/// Single directional shadow map fitted to a fixed sphere (the arena), so it never shimmers.
struct ShadowSettings {
    bool enabled = true;
    Vec3 center{0.0f};
    float radius = 40.0f;
    float strength = 1.0f;     ///< 0 = no darkening, 1 = full shadow.
    float depthBias = 0.0015f; ///< In light NDC depth.
    float normalOffset = 0.06f;
};

/// HDR post chain: bloom -> exposure -> ACES -> grade -> vignette -> grain -> sRGB.
struct PostSettings {
    float exposure = 1.0f;
    bool bloom = true;
    float bloomIntensity = 0.6f;
    float bloomThreshold = 1.0f;
    float bloomKnee = 0.5f;
    float bloomRadius = 1.0f;
    float vignette = 0.3f;
    float aoIntensity = 0.0f; ///< Screen-space ambient occlusion (0 = off).
    float aoRadius = 0.9f;    ///< World metres.
    float grain = 0.025f;
    float saturation = 1.0f;
    float contrast = 1.0f;
    Vec3 lift{0.0f};
    Vec3 gain{1.0f};
};

struct RenderScene {
    std::vector<DrawItem> draws;
    std::vector<PointLight> pointLights; ///< First kMaxPointLights are used.
    Vec3 lightDir{-0.35f, -0.85f, -0.25f};
    Vec3 lightColor{1.4f, 1.15f, 0.85f}; // dawn
    float lightWrap = 0.15f;              ///< Diffuse wrap (0 = Lambert).
    Vec3 ambientColor{0.12f, 0.13f, 0.18f};       ///< Sky (upward-facing) ambient.
    Vec3 ambientGroundColor{0.12f, 0.13f, 0.18f}; ///< Ground (downward-facing) ambient.
    /// Soft unshadowed light on environment surfaces (kMapSurface): the overcast sky's direction.
    Vec3 fillDir{0.3f, -0.7f, -0.6f};
    Vec3 fillColor{0.0f};
    Vec3 skyGlow{0.0f}; ///< Light in the sky dome and its reflections toward -Z.
    float skyClouds = 1.0f;
    Vec3 fogColor{0.35f, 0.38f, 0.42f};
    float fogDensity = 0.035f;
    float fogHeightDensity = 0.0f; ///< Extra fog that thickens below fogBaseHeight.
    float fogHeightFalloff = 0.5f;
    float fogBaseHeight = 0.0f;
    float fogMax = 1.0f;
    Vec4 clearColor{0.22f, 0.24f, 0.28f, 1.0f}; // stagnant dawn (linear HDR)
    float time = 0.0f;                          ///< Seconds; animates film grain.
    ShadowSettings shadow{};
    PostSettings post{};
};

class Renderer {
public:
    static constexpr int kFramesInFlight = 2;
    /// Joint matrices per frame shared by every skinned draw (64 B each).
    static constexpr uint32_t kMaxSkinJoints = 4096;

    Renderer() = default;
    ~Renderer();

    void init(SDL_Window* window, uint32_t width, uint32_t height, bool vsync = true);
    void shutdown();
    void resize(uint32_t width, uint32_t height);
    /// Block until the GPU finishes all submitted work (safe to destroy GPU resources).
    void waitIdle();

    /// Blocks until the GPU is ready for another frame. Call before reading input and the clock: they are
    /// then as fresh as possible, and frame times follow the GPU's steady pace.
    void waitForFrame();
    void beginFrame();
    void drawScene(const Camera& camera, const RenderScene& scene);
    void endFrame(const std::function<void(VkCommandBuffer)>& imguiDraw = {});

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
    };

    void createPipelines();
    void destroyPipelines();
    void createDepth();
    void destroyDepth();
    void createFrameResources();
    void destroyFrameResources();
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
    VkPipeline createMeshPipeline(BlendMode mode, bool skinned = false);
    VkPipeline createShadowPipeline(bool skinned = false);
    /// Copies this frame's skin palettes into the joint buffer; fills skinOffsets_ per draw.
    void uploadSkinPalettes(const RenderScene& scene);
    [[nodiscard]] int32_t skinOffset(const RenderScene& scene, const DrawItem& item) const;
    VkPipeline createFullscreenPipeline(VkShaderModule frag, VkFormat format, bool additive);
    void recordShadowPass(VkCommandBuffer cmd, const RenderScene& scene);
    void recordMainPass(VkCommandBuffer cmd, const Camera& camera, const RenderScene& scene);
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

    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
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
    VkShaderModule shadowVertModule_ = VK_NULL_HANDLE;
    VkShaderModule skinnedVertModule_ = VK_NULL_HANDLE;
    VkShaderModule skinnedShadowVertModule_ = VK_NULL_HANDLE;
    VkShaderModule postVertModule_ = VK_NULL_HANDLE;
    VkShaderModule bloomDownModule_ = VK_NULL_HANDLE;
    VkShaderModule bloomUpModule_ = VK_NULL_HANDLE;
    VkShaderModule compositeModule_ = VK_NULL_HANDLE;
    VkShaderModule aoModule_ = VK_NULL_HANDLE;
    VkShaderModule aoBlurModule_ = VK_NULL_HANDLE;

    // Scene pipelines (HDR target) + shadow.
    VkPipeline alphaPipeline_ = VK_NULL_HANDLE;
    VkPipeline additivePipeline_ = VK_NULL_HANDLE;
    VkPipeline shadowPipeline_ = VK_NULL_HANDLE;
    VkPipeline skinnedPipeline_ = VK_NULL_HANDLE;
    VkPipeline skinnedAlphaPipeline_ = VK_NULL_HANDLE;
    VkPipeline skinnedAdditivePipeline_ = VK_NULL_HANDLE;
    VkPipeline skinnedShadowPipeline_ = VK_NULL_HANDLE;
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
    AllocatedImage shadowImage_{};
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
