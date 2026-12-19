// Player presentation: Scoriath's animated model (or the capsule stand-in), ember glow.
#include "game_app.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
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
    if (!player_.windups.empty()) {
        in.aimForward = player_.windups.front().dir;
    }
    in.dashing = dashActive();
    in.dashDir = player_.dashDir;
    return in;
}

void GameApp::updatePlayerAnimation(float dt) {
    playerAnim_.syncReload(player_.reloadTimer, player_.reloadDuration);
    const float before = playerAnim_.actionPhase(PlayerAction::Reload);
    playerAnim_.update(dt, playerAnimInput());
    if (player_.reloading && crossedReloadImpact(before, playerAnim_.actionPhase(PlayerAction::Reload))) {
        sounds_.play(Sfx::ReloadImpact);
        for (const auto& palm : playerAnim_.palms()) {
            burstLava(nu::Vec3{palm[3]}, nu::Vec3{palm[1]});
        }
    }
}

void GameApp::burstLava(const nu::Vec3& at, const nu::Vec3& direction) {
    if (impactFlashes_.size() >= 6) {
        impactFlashes_.erase(impactFlashes_.begin());
    }
    impactFlashes_.push_back({at, {1.0f, 0.32f, 0.055f}, 3.2f, 9.0f, 0.0f, 0.22f});
    for (int i = 0; i < 24 && impactParticles_.size() < 400; ++i) {
        const float a = static_cast<float>(i) * 2.4f;
        const float spread = 0.35f + static_cast<float>(i % 7) * 0.38f;
        ImpactParticle p;
        p.position = at;
        p.lava = i % 3 != 0;
        p.velocity = direction * 1.5f + nu::Vec3{spread * std::cos(a), 5.2f - spread, spread * std::sin(a)};
        p.scale = 0.045f + 0.018f * static_cast<float>(i % 5);
        p.lifetime = 0.38f + 0.04f * static_cast<float>(i % 7);
        impactParticles_.push_back(p);
    }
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

    const float phase = playerAnim_.actionPhase(PlayerAction::Reload);
    if (phase > 0.0f) {
        const float heat = std::clamp(std::min(phase / kReloadImpact, (0.8f - phase) * 4.0f), 0.0f, 1.0f);
        for (const auto& palm : playerAnim_.palms()) {
            const nu::Vec3 at{palm[3]};
            scene.pointLights.push_back({at, 1.55f, {1.0f, 0.28f, 0.04f}, 5.0f * heat});
            const float burst = std::clamp(1.0f - std::abs(phase - .58f) * 6.0f, 0.0f, 1.0f);
            for (int i = 0; i < 7 && heat > .2f; ++i) {
                const float f = static_cast<float>(i);
                const float a = f * 2.4f + phase * 7;
                const float size = heat * (.12f + burst * .52f) * (.8f + .3f * std::sin(f * 9 + phase * 52));
                const auto offset = nu::Vec3{std::cos(a), 0, std::sin(a)} * (.02f * f);
                nu::DrawItem flame;
                flame.mesh = &taperMesh_;
                flame.transform = glm::translate(nu::Mat4{1}, at + offset + nu::Vec3{0, size * .5f, 0});
                flame.transform = glm::scale(flame.transform, nu::Vec3{.12f * heat, size, .12f * heat});
                flame.transform[1] += nu::Vec4{offset * (burst + .4f), 0};
                flame.material.baseColor = {1, .14f, .01f, heat * .76f};
                flame.material.emissive = {3.8f, .45f + .4f * burst, .015f, 1};
                flame.blend = nu::BlendMode::Additive;
                flame.castShadow = false;
                scene.draws.push_back(flame);
            }
        }
    }
    // A coal held in the casting hand; it flares on every cast.
    const float flash = playerAnim_.castFlash();
    scene.pointLights.push_back(
        {playerAnim_.castHandPosition(), 2.6f + 2.0f * flash, {1.0f, 0.5f, 0.16f}, 1.0f + 7.0f * flash});
}

} // namespace nine
