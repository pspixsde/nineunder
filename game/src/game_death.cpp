// His death: what the world does while he goes down, his fire going out, the slow camera and the
// staging of the death screen. The fall itself is the `death` clip (molten/clips.py).
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"
#include "surface.hpp"
#include "ui/menus.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr float kSlide = 0.45f;        // seconds until his own speed is spent
constexpr float kSkipFrom = 1.0f;      // before that a press is still the fight
constexpr float kSkipRate = 9.0f;      // how much faster the screen comes up once skipped
constexpr float kViewFrom = 0.1f;      // the camera sets off,
constexpr float kViewTime = 2.6f;      // and is there
constexpr float kViewTurn = 58.0f;     // degrees round to his side
constexpr float kViewPitch = -19.0f;
constexpr float kViewDistance = 4.4f;
constexpr float kViewPivot = 0.55f;    // metres over the ground
constexpr float kViewClear = 3.4f;     // metres that must be free on that side

float smooth(float t, float from, float to) {
    const float x = std::clamp((t - from) / (to - from), 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

float smoother(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f);
}

} // namespace

void GameApp::beginDeath() {
    death_ = Death{};
    const nu::Vec3 v = character().velocity();
    death_.slide = {v.x, 0.0f, v.z};
    if (const float speed = glm::length(death_.slide); speed > kPlayerRunSpeed) {
        death_.slide *= kPlayerRunSpeed / speed; // a dash ends with him
    }
    player_.dashTimer = 0.0f;
    if (const int here = placeHere(); here >= 0 && here < static_cast<int>(encounter_.places.size())) {
        death_.place = encounter_.places[static_cast<size_t>(here)].title;
    } else if (inComb()) {
        death_.place = "VELMORA'S COMB";
    }
    // The side with more room, so that the camera never goes round into a wall.
    float best = kViewClear;
    for (const float side : {1.0f, -1.0f}) {
        nu::Camera look = camera();
        look.setTarget(character().position());
        look.yaw += side * kViewTurn;
        look.pitch = kViewPitch;
        const auto hit = physics().raycast(character().position(), -look.forward(), kViewDistance, blocksCamera);
        const float room = hit ? hit->distance : kViewDistance;
        if (room > best) {
            best = room;
            death_.viewTurn = side * kViewTurn;
        }
    }
}

void GameApp::updateDeath(float dt) {
    const float before = death_.time;
    death_.time += dt;
    player_.damageFlash = std::max(0.0f, player_.damageFlash - dt);
    player_.healGlow = std::max(0.0f, player_.healGlow - 2.0f * dt);

    // What he had of a run carries him on a little; then only the ground under him.
    const float speed = glm::length(death_.slide) * (1.0f - smooth(death_.time, 0.0f, kSlide));
    character().setMoveSpeedMultiplier(speed / kPlayerRunSpeed);
    character().update(dt, speed > 0.4f ? glm::normalize(death_.slide) : nu::Vec3{0.0f}, false);
    updateCameraCollision(dt);

    updatePlayerAnimation(dt);
    const auto passed = [&](float at) { return before < at && at <= death_.time; };
    const auto lands = [&](float share, float shake, int ash) {
        const nu::Vec3 at = playerAnim_.bodyPoints()[0];
        const nu::Vec3 ground{at.x, playerAnim_.modelTransform()[3].y, at.z};
        sounds_.playAt(Sfx::FinisherSlam, ground, share);
        cameraFeel_.shake(tuning_.feel.shakeSlam * shake);
        for (int i = 0; i < 6; ++i) { // from under his edges, not out of his back
            const float a = 1.0472f * static_cast<float>(i);
            motes_.puffAsh(ground + 0.75f * nu::Vec3{std::cos(a), 0.0f, std::sin(a)}, ash);
        }
    };
    for (const float step : kDeathSteps) {
        if (passed(step)) {
            sounds_.play(Sfx::Step);
        }
    }
    if (passed(kDeathKnees)) {
        lands(0.45f, 0.35f, 1);
    }
    if (passed(kDeathDown)) {
        lands(0.9f, 0.8f, 2);
    }

    // The world goes on without him: a blow that has begun still falls, then they lose interest and walk
    // home. What flies lands, what burns burns out.
    updateEnemyAi(dt);
    updateSwarm(dt);
    updateProjectiles(dt);
    updateLavaWaves(dt);
    updateZonesAndBurns(dt);
    updateVfx(dt);
    updateBreakables(dt);
    updateDamageNumbers(dt);
    enemyAnim_.update(dt, enemies_, tuning_);
    updateDenChains(dt);
    updateBridgeChains(dt);
    worldMoved_ = true;

    bool pressed = input().consumeKeyPressed(nu::Key::Enter);
    if (pressed && deathMenuUp()) {
        startPlay();
        return;
    }
    pressed |= consumeActionPressed(Action::Ultimate);
    pressed |= consumeActionPressed(Action::Barrier);
    if (pressed) {
        skipDeath();
    }
    runDevAbilityPlan(dt);
}

void GameApp::skipDeath() {
    death_.skipped = death_.skipped || death_.time > kSkipFrom;
}

bool GameApp::deathMenuUp() const {
    return death_.shown > ui::kDeathMenuAt;
}

void GameApp::advanceDeathScreen(float dt) {
    if (input().mousePressed(nu::MouseButton::Left)) {
        skipDeath();
    }
    death_.shown += dt * (death_.skipped && !deathMenuUp() ? kSkipRate : 1.0f);
}

float GameApp::deathGlow() const {
    // It ebbs with him, gutters up once as he lifts his head, and is all but out once he is down.
    const float t = death_.time;
    const float ebb = 1.0f - 0.62f * smooth(t, 0.15f, 1.25f);
    const float last = 0.42f * smooth(t, 1.4f, 1.85f) * (1.0f - smooth(t, 1.95f, 2.35f));
    return (ebb + last) * (1.0f - 0.72f * smooth(t, 2.2f, 3.8f)); // a coal is left in the ash
}

void GameApp::applyDeathView(float alpha) {
    // Only the picture, as in the finisher: round to his side, down to him and in.
    const float t = death_.time - (worldMoved_ ? (1.0f - alpha) * nu::kFixedDt : 0.0f);
    const float w = smoother((t - kViewFrom) / kViewTime);
    nu::Camera& cam = camera();
    const float reach = std::min(cameraReach_.reach(), cam.distance());
    const float drift = 7.0f * (1.0f - std::exp(-std::max(0.0f, t - 2.0f) / 9.0f)); // it never quite stands still
    const float side = death_.viewTurn < 0.0f ? -1.0f : 1.0f;
    cam.yaw += death_.viewTurn * w + side * drift;
    cam.pitch = glm::mix(cam.pitch, kViewPitch, w);
    cam.setPivot(glm::mix(kPlayerShoulderAboveCenter + 0.25f, kViewPivot - kPlayerFootOffset, w), glm::mix(kCameraShoulder, 0.0f, w), 0.15f);
    const nu::Vec3 ahead{playerAnim_.modelTransform()[2]};
    cam.setTarget(cameraTarget() - ahead * (kDeathBack * w));
    float distance = glm::mix(reach, kViewDistance, w);
    if (const auto hit = physics().raycast(cam.pivot(), -cam.forward(), distance + 0.35f, blocksCamera)) {
        distance = std::min(distance, std::max(0.6f, hit->distance - 0.35f));
    }
    cam.setMaxDistance(distance);
}

nu::PointLight GameApp::deathLight() {
    // A cold light from beyond him, so that he can be read against the ground when his own is gone.
    const nu::Mat4& at = playerAnim_.modelTransform();
    const nu::Vec3 away = glm::normalize(nu::Vec3{camera().forward().x, 0.0f, camera().forward().z});
    const nu::Vec3 over = nu::Vec3{at[3]} + playerAnim_.renderOffset() - nu::Vec3{at[2]} * kDeathBack + away * 1.3f + nu::Vec3{0.0f, 2.1f, 0.0f};
    return {over, 6.0f, {0.50f, 0.62f, 0.80f}, 5.0f * smooth(death_.time, 2.7f, 4.2f)};
}

void GameApp::layOnGround(PlayerAnimInput& in, float back) const {
    // The slope where he comes to lie. A drop or a wall beside him is no slope.
    const nu::Vec3 ahead{playerAnim_.modelTransform()[2]};
    const nu::Vec3 left{playerAnim_.modelTransform()[0]};
    const nu::Vec3 middle = in.position - ahead * back;
    const float here = terrain_.surfaceHeight(in.position);
    const auto rise = [&](const nu::Vec3& to, float from) {
        const float d = terrain_.surfaceHeight(to) - from;
        return std::abs(d) < 0.8f ? d : 0.0f;
    };
    in.groundRise = rise(middle, here);
    const float from = here + in.groundRise;
    const float along = 0.5f * (rise(middle + ahead * 0.9f, from) - rise(middle - ahead * 0.9f, from)) / 0.9f;
    const float across = 0.5f * (rise(middle + left * 0.5f, from) - rise(middle - left * 0.5f, from)) / 0.5f;
    in.groundUp = glm::normalize(nu::Vec3{0.0f, 1.0f, 0.0f} - ahead * along - left * across);
}

} // namespace nine
