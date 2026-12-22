#include "nu/ui/imgui_layer.hpp"

#include "nu/core/log.hpp"

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <stdexcept>

namespace nu {
namespace {

void checkVk(VkResult err) {
    if (err != 0) {
        throw std::runtime_error("ImGui Vulkan error");
    }
}

} // namespace

void ImGuiLayer::init(SDL_Window* window, Renderer& renderer) {
    renderer_ = &renderer;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
#ifdef ImGuiConfigFlags_DockingEnable
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
#endif
    ImGui::StyleColorsDark();

    VkDescriptorPoolSize poolSizes[] = {
        {VK_DESCRIPTOR_TYPE_SAMPLER, 1000},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1000},
        {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1000},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1000},
        {VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1000},
        {VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1000},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1000},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1000},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1000},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1000},
        {VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 1000},
    };
    VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = 1000;
    poolInfo.poolSizeCount = static_cast<uint32_t>(std::size(poolSizes));
    poolInfo.pPoolSizes = poolSizes;
    checkVk(vkCreateDescriptorPool(renderer.device().device(), &poolInfo, nullptr, &imguiPool_));

    ImGui_ImplSDL3_InitForVulkan(window);

    // imgui + volk: load Vulkan entry points through the instance/device procs.
    VkInstance instance = renderer.device().instance();
    VkDevice device = renderer.device().device();
    struct LoaderCtx {
        VkInstance instance;
        VkDevice device;
    } loaderCtx{instance, device};
    // Prefer instance proc addr first: many Vulkan entry points ImGui loads are
    // instance-level (surface / physical-device queries). Asking the device for
    // those triggers VALIDATION-vkGetDeviceProcAddr-device warnings.
    if (!ImGui_ImplVulkan_LoadFunctions(
            VK_API_VERSION_1_3,
            [](const char* name, void* user) -> PFN_vkVoidFunction {
                const auto* ctx = static_cast<const LoaderCtx*>(user);
                if (PFN_vkVoidFunction fn = reinterpret_cast<PFN_vkVoidFunction>(
                        vkGetInstanceProcAddr(ctx->instance, name))) {
                    return fn;
                }
                if (ctx->device != VK_NULL_HANDLE) {
                    return reinterpret_cast<PFN_vkVoidFunction>(vkGetDeviceProcAddr(ctx->device, name));
                }
                return nullptr;
            },
            &loaderCtx)) {
        throw std::runtime_error("ImGui_ImplVulkan_LoadFunctions failed");
    }

    ImGui_ImplVulkan_InitInfo initInfo{};
    initInfo.ApiVersion = VK_API_VERSION_1_3;
    initInfo.Instance = instance;
    initInfo.PhysicalDevice = renderer.device().physicalDevice();
    initInfo.Device = device;
    initInfo.QueueFamily = renderer.device().graphicsQueueFamily();
    initInfo.Queue = renderer.device().graphicsQueue();
    initInfo.DescriptorPool = imguiPool_;
    initInfo.MinImageCount = 2;
    initInfo.ImageCount = std::max(2u, renderer.imageCount());
    initInfo.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    initInfo.CheckVkResultFn = checkVk;

#if defined(IMGUI_IMPL_VULKAN_HAS_DYNAMIC_RENDERING)
    initInfo.UseDynamicRendering = true;
    VkFormat colorFormat = renderer.swapchainFormat();
    initInfo.PipelineInfoMain.PipelineRenderingCreateInfo = {};
    initInfo.PipelineInfoMain.PipelineRenderingCreateInfo.sType =
        VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    initInfo.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    initInfo.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &colorFormat;
#endif

    if (!ImGui_ImplVulkan_Init(&initInfo)) {
        throw std::runtime_error("ImGui_ImplVulkan_Init failed");
    }
    ready_ = true;
    NU_LOG_INFO("ImGui layer ready");
}

void ImGuiLayer::shutdown() {
    if (!ready_ || !renderer_) {
        return;
    }
    vkDeviceWaitIdle(renderer_->device().device());
    for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
        destroyTexture(*texture);
    }
    ImGui_ImplVulkan_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    if (imguiPool_) {
        vkDestroyDescriptorPool(renderer_->device().device(), imguiPool_, nullptr);
        imguiPool_ = VK_NULL_HANDLE;
    }
    fonts_.clear();
    ready_ = false;
    renderer_ = nullptr;
}

ImFont* ImGuiLayer::addFont(const std::string& key, const std::filesystem::path& file, bool makeDefault) {
    if (!std::filesystem::exists(file)) {
        NU_LOG_WARN("Font not found: {}", file.string());
        return nullptr;
    }
    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig config{};
    config.OversampleH = 2;
    config.OversampleV = 2;
    ImFont* loaded = io.Fonts->AddFontFromFileTTF(file.string().c_str(), 16.0f, &config);
    if (!loaded) {
        NU_LOG_WARN("Font failed to load: {}", file.string());
        return nullptr;
    }
    fonts_[key] = loaded;
    if (makeDefault) {
        io.FontDefault = loaded;
    }
    return loaded;
}

ImFont* ImGuiLayer::font(std::string_view key) const {
    const auto it = fonts_.find(std::string(key));
    if (it != fonts_.end()) {
        return it->second;
    }
    return ImGui::GetIO().FontDefault ? ImGui::GetIO().FontDefault : ImGui::GetFont();
}

void ImGuiLayer::processEvent(const SDL_Event& event) {
    if (ready_) {
        ImGui_ImplSDL3_ProcessEvent(&event);
    }
}

void ImGuiLayer::beginFrame() {
    if (!ready_) {
        return;
    }
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    if (fixedDelta_ > 0.0f) {
        ImGui::GetIO().DeltaTime = fixedDelta_;
    }
    ImGui::NewFrame();
}

void ImGuiLayer::endFrame(VkCommandBuffer cmd) {
    if (!ready_) {
        return;
    }
    ImGui::Render();
    // imgui's own backend submits each upload separately and waits for the whole GPU to finish it: several
    // milliseconds whenever text appears in a new size. Here uploads are part of the frame.
    for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
        if (texture->Status == ImTextureStatus_WantCreate || texture->Status == ImTextureStatus_WantUpdates) {
            uploadTexture(cmd, *texture);
        } else if (texture->Status == ImTextureStatus_WantDestroy &&
                   texture->UnusedFrames > Renderer::kFramesInFlight) {
            destroyTexture(*texture);
        }
    }
}

void ImGuiLayer::draw(VkCommandBuffer cmd) {
    if (!ready_) {
        return;
    }
    ImDrawData* data = ImGui::GetDrawData();
    data->Textures = nullptr; // endFrame() took care of them
    ImGui_ImplVulkan_RenderDrawData(data, cmd);
}

void ImGuiLayer::uploadTexture(VkCommandBuffer cmd, ImTextureData& texture) {
    VulkanDevice& device = renderer_->device();
    const bool create = texture.Status == ImTextureStatus_WantCreate;
    if (create) {
        auto* created = new Texture();
        created->image = device.createImage(
            {static_cast<uint32_t>(texture.Width), static_cast<uint32_t>(texture.Height), 1},
            VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
        created->set = ImGui_ImplVulkan_AddTexture(created->image.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        texture.SetTexID(reinterpret_cast<ImTextureID>(created->set));
        texture.BackendUserData = created;
    }
    const VkImage image = static_cast<Texture*>(texture.BackendUserData)->image.image;

    // A new texture is copied whole, which also clears it; later only the part that changed.
    const ImTextureRect rect = create ? ImTextureRect{0, 0, static_cast<unsigned short>(texture.Width),
                                                      static_cast<unsigned short>(texture.Height)}
                                      : texture.UpdateRect;
    const size_t rowBytes = static_cast<size_t>(rect.w) * static_cast<size_t>(texture.BytesPerPixel);
    AllocatedBuffer staging = device.createBuffer(
        rowBytes * rect.h, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_AUTO,
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT);
    for (int row = 0; row < rect.h; ++row) {
        std::memcpy(static_cast<std::byte*>(staging.info.pMappedData) + rowBytes * static_cast<size_t>(row),
                    texture.GetPixelsAt(rect.x, rect.y + row), rowBytes);
    }
    vmaFlushAllocation(device.allocator(), staging.allocation, 0, VK_WHOLE_SIZE);

    VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.imageMemoryBarrierCount = 1;
    dependency.pImageMemoryBarriers = &barrier;

    // The frame before this one may still be drawing text from it.
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.oldLayout = create ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    vkCmdPipelineBarrier2(cmd, &dependency);

    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageOffset = {rect.x, rect.y, 0};
    region.imageExtent = {rect.w, rect.h, 1};
    vkCmdCopyBufferToImage(cmd, staging.buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    vkCmdPipelineBarrier2(cmd, &dependency);

    device.retireBuffer(staging, Renderer::kFramesInFlight);
    texture.SetStatus(ImTextureStatus_OK);
}

void ImGuiLayer::destroyTexture(ImTextureData& texture) {
    if (auto* owned = static_cast<Texture*>(texture.BackendUserData)) {
        ImGui_ImplVulkan_RemoveTexture(owned->set);
        renderer_->device().destroyImage(owned->image);
        delete owned;
        texture.SetTexID(ImTextureID_Invalid);
        texture.BackendUserData = nullptr;
    }
    texture.SetStatus(ImTextureStatus_Destroyed);
}

} // namespace nu
