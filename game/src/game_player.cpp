// Player presentation: Scoriath's animated model (or the capsule stand-in), ember glow.
#include "game_app.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

[[nodiscard]] float smoothstep01(float lo, float hi, float x) {
    const float t = std::clamp((x - lo) / (hi - lo), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

float GameApp::emberScale() const {
    // Slow breathing (~0.5 Hz, +-25%), flares on cast / hurt / ult, dimmed when he is weak.
    const float time = static_cast<float>(ImGui::GetTime());
    float s = 1.0f + 0.25f * std::sin(time * 3.14159265f);
    s += 1.5f * playerAnim_.castFlash();
    s += 1.2f * std::clamp(player_.damageFlash / 0.45f, 0.0f, 1.0f);
    if (ultActive()) {
        s += 1.0f;
    }
    const float hpFrac = run_.maxHp > 0.0f ? run_.hp / run_.maxHp : 1.0f;
    s *= 0.55f + 0.45f * smoothstep01(0.0f, 0.35f, hpFrac);
    if (screen_ == AppScreen::Intro) { // the cracks reignite as he wakes
        s *= 0.04f + 0.96f * smoothstep01(1.5f, 5.0f, introTime_);
    }
    return s;
}

PlayerAnimInput GameApp::playerAnimInput() {
    PlayerAnimInput in;
    in.position = character().position();
    // In the intro he lies facing the gate however the camera drifts.
    in.aimForward = screen_ == AppScreen::Intro ? nu::Vec3{0.0f, 0.0f, -1.0f} : playerFlatForward();
    in.dashing = dashActive();
    in.dashDir = player_.dashDir;
    return in;
}

void GameApp::updatePlayerAnimation(float dt) {
    playerAnim_.update(dt, playerAnimInput());
}

void GameApp::drawPlayer(nu::RenderScene& scene) {
    const float hurt = std::clamp(player_.damageFlash / 0.45f, 0.0f, 1.0f);
    if (!playerAnim_.ready()) {
        nu::DrawItem player;
        player.mesh = &playerMesh_;
        player.transform = glm::translate(nu::Mat4{1.0f}, character().position());
        player.material.baseColor =
            ultActive() ? nu::Vec4{0.95f, 0.45f, 0.18f, 1.0f} : nu::Vec4{0.72f, 0.28f, 0.22f, 1.0f};
        player.material.emissive = ultActive() ? nu::Vec4{1.6f, 0.55f, 0.1f, 1.0f} : nu::Vec4{0.0f};
        player.material.roughness = 0.7f;
        player.material.rim = {1.0f, 0.45f, 0.15f, 0.6f}; // ember silhouette
        scene.draws.push_back(player);
        return;
    }

    // Ember rim keeps the dark silhouette readable; the ultimate sets him smouldering.
    nu::Vec3 emissive = hurt * nu::Vec3{0.9f, 0.18f, 0.1f};
    nu::Vec4 rim{1.0f, 0.45f, 0.15f, 0.45f};
    if (ultActive()) {
        emissive += nu::Vec3{0.45f, 0.14f, 0.03f};
        rim = {1.0f, 0.4f, 0.12f, 1.0f};
    }
    playerAnim_.appendDraws(scene.draws, rim, emissive, emberScale());

    // A coal held in the casting hand; it flares on every cast.
    const float flash = playerAnim_.castFlash();
    scene.pointLights.push_back(
        {playerAnim_.castHandPosition(), 2.6f + 2.0f * flash, {1.0f, 0.5f, 0.16f}, 1.0f + 7.0f * flash});
}

} // namespace nine
