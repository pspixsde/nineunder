#pragma once

#include "nu/audio/audio_engine.hpp"
#include "nu/core/time.hpp"
#include "nu/perf_log.hpp"
#include "nu/platform/input.hpp"
#include "nu/platform/window.hpp"
#include "nu/render/camera.hpp"
#include "nu/render/renderer.hpp"
#include "nu/physics/physics_world.hpp"
#include "nu/physics/character_controller.hpp"
#include "nu/scene/world.hpp"
#include "nu/ui/imgui_layer.hpp"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace nu {

struct ApplicationDesc {
    std::string title = "Nine Under";
    int windowWidth = 1600;
    int windowHeight = 900;
    bool fullscreen = false;
};

/// Owns the main loop: fixed 60 Hz sim + interpolated render.
class Application {
public:
    explicit Application(ApplicationDesc desc = {});
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    /// Recognized engine flags: `--screenshot <png>` with `--screenshot-after <seconds>`
    /// captures one frame and then quits (for automated visual checks). `--fixedstep 1` advances
    /// every frame by exactly one tick, so two builds draw the same frame. `--perf <csv>` with
    /// `--perf-after` / `--perf-for <seconds>` measures that stretch, logs a summary and quits;
    /// `--vsync 0` uncaps it.
    int run(int argc = 0, char** argv = nullptr);

protected:
    /// Called before the player's character controller is created (capsule size, speed).
    virtual void configureCharacter(CharacterDesc& /*desc*/) {}
    virtual void onInit() {}
    virtual void onShutdown() {}
    virtual void onFixedUpdate(float dt);
    virtual void onVariableUpdate(float dt);
    virtual void onRender(float alpha);
    /// Default: quit. Override for main-menu / pause flows.
    virtual void onEscapePressed();

    void requestQuit() { running_ = false; }

    /// Command-line arguments (excluding the executable path).
    [[nodiscard]] const std::vector<std::string>& args() const { return args_; }
    /// Value following `name` (e.g. "--start"), if present.
    [[nodiscard]] std::optional<std::string> argValue(std::string_view name) const;

    Window& window() { return *window_; }
    Input& input() { return *input_; }
    Renderer& renderer() { return *renderer_; }
    PhysicsWorld& physics() { return *physics_; }
    CharacterController& character() { return *character_; }
    SceneWorld& scene() { return *scene_; }
    Camera& camera() { return camera_; }
    ImGuiLayer& imgui() { return *imgui_; }
    AudioEngine& audio() { return *audio_; }
    [[nodiscard]] float fps() const { return clock_.fps(); }
    /// `--fixedstep`: runs must repeat exactly (seed random generators with a constant).
    [[nodiscard]] bool deterministic() const { return fixedStep_; }

    bool freeCameraMode_ = false;
    /// When false, character/camera gameplay input is skipped (e.g. main menu).
    bool gameplayActive_ = true;
    /// When set, the third-person character moves along this (x, z) wish this tick instead of
    /// the move input (e.g. a dash). Length is clamped to 1; speed comes from the controller.
    std::optional<Vec3> moveOverride_;

private:
    void initSystems();
    void shutdownSystems();
    void processEvents();
    /// Camera look and zoom, every rendered frame: the simulation runs at 60 Hz, the eye is faster.
    void updateLook(float frameDt);
    void updateScreenshots(float frameDt);
    void updatePerfLog(const PerfLog::Frame& frame);

    ApplicationDesc desc_;
    bool running_ = false;

    std::unique_ptr<Window> window_;
    std::unique_ptr<Input> input_;
    std::unique_ptr<Renderer> renderer_;
    std::unique_ptr<PhysicsWorld> physics_;
    std::unique_ptr<CharacterController> character_;
    std::unique_ptr<SceneWorld> scene_;
    std::unique_ptr<ImGuiLayer> imgui_;
    std::unique_ptr<AudioEngine> audio_;
    Camera camera_;
    Clock clock_;

    std::vector<std::string> args_;
    std::optional<std::filesystem::path> autoShotPath_;
    float autoShotAfter_ = 2.0f;
    float elapsed_ = 0.0f;
    bool autoShotRequested_ = false;
    bool fixedStep_ = false;
    PerfLog perf_;
    std::optional<std::filesystem::path> perfPath_;
    float perfAfter_ = 3.0f;
    float perfFor_ = 10.0f;
    float perfElapsed_ = 0.0f;
};

} // namespace nu
