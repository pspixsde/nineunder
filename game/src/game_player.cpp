// Player presentation: Scoriath's animated model (or the capsule stand-in), ember glow.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"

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
    s += fury_;
    s += 0.4f * player_.healGlow; // an Imp's fire runs into him
    s += 0.35f * xpTrails_.warmth();
    const float hpFrac = run_.maxHp > 0.0f ? run_.hp / run_.maxHp : 1.0f;
    s *= 0.55f + 0.45f * smoothstep01(0.0f, 0.35f, hpFrac);
    if (screen_ == AppScreen::Intro) { // the cracks reignite as he wakes
        s *= 0.04f + 0.96f * smoothstep01(1.5f, 5.0f, introTime_);
    }
    if (screen_ == AppScreen::Death) {
        s *= deathGlow();
    }
    return s;
}

PlayerAnimInput GameApp::playerAnimInput() {
    PlayerAnimInput in;
    in.position = character().position();
    // In the intro he lies facing the gate however the camera drifts; past it he looks where the path goes.
    const bool ahead = screen_ == AppScreen::Intro || (screen_ == AppScreen::Cutscene && cutscene_.kind == CutsceneKind::Vale);
    in.aimForward = ahead ? nu::Vec3{0.0f, 0.0f, -1.0f} : playerFlatForward();
    in.walking = ahead && screen_ == AppScreen::Cutscene;
    if (!player_.windups.empty()) {
        in.aimForward = player_.windups.front().dir;
    }
    if (player_.caughtBy >= 0) {
        in.aimForward = flatDir(in.position, enemies_[static_cast<size_t>(player_.caughtBy)].position);
    } else if (player_.knock.active()) {
        in.aimForward = -player_.knock.dir; // whoever struck him sees his face
        layOnGround(in, kKnockBack);
    }
    if (player_.bonds.active()) {
        in.aimForward = player_.bonds.front;
    }
    if (player_.toll.active()) {
        in.aimForward = player_.toll.dir;
    }
    in.dashing = dashActive() || player_.finisher.active() || player_.toll.working();
    in.dashDir = dashActive() ? player_.dashDir : player_.toll.working() ? player_.toll.dir : player_.finisher.dir;
    if (screen_ == AppScreen::Death) {
        layOnGround(in, kDeathBack);
    }
    in.airborne = footing_.airborne();
    in.wade = footing_.inInk();
    in.sink = footing_.sink();
    in.onGround = character().onGround();
    return in;
}

nu::Vec3 GameApp::playerFeet() {
    return character().position() - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f};
}

void GameApp::updatePlayerFooting(float dt) {
    const nu::Vec3 feet = playerFeet();
    const nu::Vec3 velocity = character().velocity();
    const auto sheet = inkPoolAt(feet);
    FootingInput in;
    in.onGround = character().onGround();
    in.verticalSpeed = velocity.y;
    in.clearance = feet.y - terrain_.surfaceHeight(feet);
    in.inkEdge = sheet ? sheet->radius - flatDistance(feet, sheet->centre) : 0.0f;
    in.moving = glm::length(nu::Vec2{velocity.x, velocity.z}) > 0.8f;
    in.dashing = dashActive();
    in.held = player_.finisher.active() || player_.toll.working();
    footing_.step(dt, in, tuning_.player);

    if (const float hard = footing_.landed(); hard > 0.0f) {
        playerAnim_.land(hard);
        cameraFeel_.kick(0.8f + 2.4f * hard);
        cameraFeel_.shake(tuning_.feel.shakeSlam * hard * hard);
        if (sheet) {
            inkFx_.plunge({feet.x, sheet->centre.y, feet.z}, 1.0f + 1.6f * hard, false, *sheet);
            sounds_.play(Sfx::InkSplat);
        } else {
            sounds_.play(Sfx::LandHeavy, 0.45f + 0.55f * hard);
            const nu::Vec3 side = glm::cross(nu::Vec3{0.0f, 1.0f, 0.0f}, playerFlatForward()) * 0.35f;
            for (const float s : {-1.0f, 1.0f}) {
                motes_.puffAsh(groundUnder(feet + side * s), static_cast<int>(static_cast<float>(tuning_.feel.footfallAsh) * (1.0f + 3.0f * hard)));
            }
        }
    }

    // The ink works on his legs for as long as it has them; a dash rips them out of it.
    const auto joints = playerAnim_.legJoints();
    std::array<InkLeg, 2> legs;
    for (size_t i = 0; i < legs.size(); ++i) { // the bone that goes through the surface: the shin, or the thigh once the knee is under
        const auto& [hip, knee, ankle] = joints[i];
        legs[i] = sheet && knee.y < sheet->centre.y + 0.05f ? InkLeg{hip, knee} : InkLeg{knee, ankle};
    }
    if (sheet && footing_.inInk() > 0.05f && !in.dashing) {
        inkFx_.wade(legs, {velocity.x, 0.0f, velocity.z}, footing_.inInk() * (0.35f + 0.65f * footing_.sunk()), *sheet, dt);
    } else {
        inkFx_.dripOff(legs, footing_.wet(), dt);
    }
    inkTear_ = std::max(0.0f, inkTear_ - dt);
    if (sheet && footing_.brokeFree()) {
        inkFx_.plunge({feet.x, sheet->centre.y, feet.z}, 2.0f, false, *sheet);
        sounds_.play(Sfx::InkPull);
        inkTear_ = 0.06f;
    } else if (sheet && in.dashing && inkTear_ <= 0.0f) {
        inkFx_.step(feet, 1.0f, *sheet);
        inkTear_ = 0.06f;
    }
}

void GameApp::updatePlayerAnimation(float dt, bool struck) {
    if (!player_.finisher.active() && !player_.toll.active()) {
        playerAnim_.syncReload(player_.reloadTimer, player_.reloadDuration);
    }
    const float before = playerAnim_.actionPhase(PlayerAction::Reload);
    const float waveBefore = playerAnim_.actionPhase(PlayerAction::LavaWave);
    PlayerAnimInput input = playerAnimInput();
    input.holdAction = struck;
    playerAnim_.update(dt, input);
    const float ground = playerAnim_.modelTransform()[3].y + footing_.sink();
    bodyFire_.update(dt, playerAnim_, screen_ == AppScreen::Death ? 0.0f : emberScale(), ground,
                     screen_ == AppScreen::Death ? 0.0f : fury_ * (player_.finisher.active() ? 0.35f : 1.0f)); // let the blow be seen
    const auto hands = playerAnim_.palms();
    abilityFx_.updateBarrier(character().position(), ground,
                             std::clamp(player_.barrierHp / (run_.maxHp * tuning_.abilities.barrier.absorbFraction), 0.0f, 1.0f),
                             std::array{nu::Vec3{hands[0][3]}, nu::Vec3{hands[1][3]}}, dt);
    if (player_.reloading && crossedReloadImpact(before, playerAnim_.actionPhase(PlayerAction::Reload))) {
        const auto palms = playerAnim_.palms();
        if (playerAnim_.reloadsOnGround()) {
            sounds_.play(Sfx::ReloadImpact);
            cameraFeel_.shake(tuning_.feel.shakeSlam);
            for (const auto& palm : palms) {
                burstLava(nu::Vec3{palm[3]}, nu::Vec3{palm[1]});
                bodyFire_.splash(nu::Vec3{palm[3]}, 9);
            }
        } else {
            sounds_.play(Sfx::ReloadClash);
            cameraFeel_.shake(tuning_.feel.shakeSlam * 0.7f);
            const nu::Vec3 between = (nu::Vec3{palms[0][3]} + nu::Vec3{palms[1][3]}) * 0.5f;
            burstSparks(between);
            bodyFire_.splash(between, 8);
        }
    }
    if (crossed(kWavePlunge, waveBefore, playerAnim_.actionPhase(PlayerAction::LavaWave))) {
        sounds_.play(Sfx::ReloadImpact);
        cameraFeel_.shake(tuning_.feel.shakeSlam);
        for (const auto& palm : playerAnim_.palms()) {
            const nu::Vec3 at{palm[3].x, terrain_.surfaceHeight(nu::Vec3{palm[3]}), palm[3].z};
            burstLava(at, nu::Vec3{0.0f, 1.0f, 0.0f});
            motes_.puffAsh(at, 14);
        }
    }
}

void GameApp::burstSparks(const nu::Vec3& at) {
    if (impactFlashes_.size() >= 6) {
        impactFlashes_.erase(impactFlashes_.begin());
    }
    impactFlashes_.push_back({at, {1.0f, 0.42f, 0.09f}, 4.0f, 14.0f, 0.0f, 0.25f});
    for (int i = 0; i < 46 && impactParticles_.size() < 400; ++i) {
        const float up = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / 46.0f; // an even ball of directions
        const float a = static_cast<float>(i) * 2.4f;
        const float flat = std::sqrt(1.0f - up * up);
        ImpactParticle p;
        p.position = at;
        p.lava = i % 4 == 0;
        p.velocity = nu::Vec3{flat * std::cos(a), up + 0.25f, flat * std::sin(a)} * (3.5f + 1.1f * static_cast<float>(i % 5));
        p.velocity += character().velocity() * 0.8f; // struck on the run: they keep up with him
        p.scale = 0.04f + 0.016f * static_cast<float>(i % 4);
        p.lifetime = 0.28f + 0.05f * static_cast<float>(i % 6);
        impactParticles_.push_back(p);
    }
}

void GameApp::eruptGround(const nu::Vec3& at, const nu::Vec3& direction, float power) {
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    const int count = static_cast<int>(16.0f * power);
    for (int i = 0; i < count && impactParticles_.size() < 600; ++i) {
        ImpactParticle p;
        p.position = at + nu::Vec3{0.45f * unit(rng_), 0.1f, 0.45f * unit(rng_)};
        p.rock = i % 4 == 0;
        p.lava = !p.rock && i % 3 != 0;
        p.velocity = direction * (1.6f + 1.4f * unit(rng_)) +
                     nu::Vec3{1.5f * unit(rng_), (6.5f + 2.6f * unit(rng_)) * std::sqrt(power), 1.5f * unit(rng_)};
        p.scale = p.rock ? 0.20f + 0.09f * unit(rng_) : 0.10f + 0.04f * unit(rng_);
        p.lifetime = (p.rock ? 1.0f : 0.7f) + 0.2f * unit(rng_);
        impactParticles_.push_back(p);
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
        player.transform = glm::translate(nu::Mat4{1.0f}, playerRenderPosition());
        player.material.baseColor =
            ultActive() ? nu::Vec4{0.95f, 0.45f, 0.18f, 1.0f} : nu::Vec4{0.72f, 0.28f, 0.22f, 1.0f};
        player.material.emissive = ultActive() ? nu::Vec4{1.6f, 0.55f, 0.1f, 1.0f} : nu::Vec4{0.0f};
        player.material.roughness = 0.7f;
        player.material.rim = {1.0f, 0.45f, 0.15f, 0.6f}; // ember silhouette
        scene.draws.push_back(player);
        return;
    }

    // A cold trace of rim holds his silhouette in the dark; the ultimate sets him smouldering.
    nu::Vec3 emissive = hurt * nu::Vec3{0.9f, 0.18f, 0.1f};
    nu::Vec4 rim{0.55f, 0.6f, 0.7f, 0.10f};
    emissive += nu::Vec3{0.12f, 0.022f, 0.003f} * fury_;
    rim = glm::mix(rim, nu::Vec4{1.0f, 0.2f, 0.03f, 0.35f}, fury_);
    playerAnim_.appendDraws(scene.draws, rim, emissive, emberScale(), fury_);

    bodyFire_.appendDraws(SpriteView(camera(), envArt_.sprite()), playerAnim_, renderAlpha_, scene.draws);
    bodyFire_.appendHotSpots(playerAnim_, scene.hotSpots);
    bodyFire_.appendLights(playerAnim_, scene.pointLights);
    const nu::Vec3 offset = playerAnim_.renderOffset();
    const float phase = playerAnim_.actionPhase(PlayerAction::Reload);
    if (phase > 0.0f) {
        const float heat = std::clamp(std::min(phase / kReloadImpact, (0.8f - phase) * 4.0f), 0.0f, 1.0f);
        for (const auto& palm : playerAnim_.palms()) {
            scene.pointLights.push_back({nu::Vec3{palm[3]} + offset, 1.55f, {1.0f, 0.28f, 0.04f}, 5.0f * heat});
        }
    }
    // He lights the ground he walks on.
    scene.pointLights.push_back({nu::Vec3{playerAnim_.modelTransform()[3]} + offset + nu::Vec3{0.0f, 0.9f, 0.0f}, 3.4f,
                                 {1.0f, 0.34f, 0.07f}, 0.9f * emberScale()});
    if (screen_ == AppScreen::Death) {
        scene.pointLights.push_back(deathLight());
    }
    // A coal held in the casting hand; it flares on every cast.
    const float flash = playerAnim_.castFlash();
    scene.pointLights.push_back(
        {playerAnim_.castHandPosition() + offset, 2.6f + 2.0f * flash, {1.0f, 0.5f, 0.16f}, (1.0f + 7.0f * flash) * (screen_ == AppScreen::Death ? deathGlow() : 1.0f)});
}

} // namespace nine
