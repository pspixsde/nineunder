#pragma once

#include "nu/render/renderer.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>

struct SDL_Window;
union SDL_Event;
struct ImFont;

namespace nu {

class ImGuiLayer {
public:
    void init(SDL_Window* window, Renderer& renderer);
    void shutdown();

    void beginFrame();
    /// > 0 replaces the measured frame time (repeatable runs).
    void setFixedDelta(float delta) { fixedDelta_ = delta; }
    void endFrame(VkCommandBuffer cmd);
    void processEvent(const SDL_Event& event);

    [[nodiscard]] bool ready() const { return ready_; }

    /// Load a TTF/OTF into the shared atlas under `key`. Glyphs rasterize on demand at any
    /// size (imgui >= 1.92), so one entry per face is enough. Returns null if loading fails.
    ImFont* addFont(const std::string& key, const std::filesystem::path& file, bool makeDefault = false);
    /// Font registered under `key`, or the current default font when missing.
    [[nodiscard]] ImFont* font(std::string_view key) const;

private:
    bool ready_ = false;
    float fixedDelta_ = 0.0f;
    std::unordered_map<std::string, ImFont*> fonts_;
    Renderer* renderer_ = nullptr;
    VkDescriptorPool imguiPool_ = VK_NULL_HANDLE;
};

} // namespace nu
