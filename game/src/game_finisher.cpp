// The finisher: who can be finished, the charge, the beats of the paired clips, the HP it gives back,
// its sparks and its camera. The rules without the game around them are in finisher.hpp.
#include "game_app.hpp"

#include "arena_fx.hpp"
#include "game_constants.hpp"
#include "game_math.hpp"
#include "kit_math.hpp"
#include "nu/core/log.hpp"

#include <algorithm>
#include <cmath>

namespace nine {
namespace {

constexpr float kPi = 3.14159265f;
// The picture while it lasts: from behind his right shoulder, close and low (the clips are staged for it).
constexpr float kViewTurn = 62.0f; // degrees off his back
constexpr float kViewPitch = -7.0f;
constexpr float kViewPitchDown = -14.0f; // for the slam: down at the ground,
constexpr float kViewTurnDown = 34.0f;   // and this much further round, so that he does not hide the victim
constexpr float kViewDistance = 4.6f;
constexpr float kViewShoulder = 0.12f;
constexpr float kViewLow = 0.65f; // a Hellhound is finished on the ground: the camera goes down with him
constexpr float kViewClear = 3.2f; // metres that must be free there, or the camera stays where it is
constexpr float kDropStagger = 0.6f; // a victim he lets go of alive

float smooth(float t, float from, float to) {
    const float x = std::clamp((t - from) / (to - from), 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

float wrapDegrees(float a) {
    return a - 360.0f * std::floor((a + 180.0f) / 360.0f);
}

float yawOf(const nu::Vec3& dir) {
    return std::atan2(dir.x, dir.z);
}

} // namespace

int GameApp::finisherTarget() {
    if (screen_ != AppScreen::Playing || freeCameraMode_ || player_.finisher.active() || player_.toll.active() || dashActive() || ultCasting() ||
        !character().onGround()) {
        return -1;
    }
    const nu::Vec3 feet = character().position() - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f};
    return pickFinisherTarget(enemies_, feet, playerFlatForward(), tuning_.finisher, [&](const Enemy& e) {
        const float distance = flatDistance(feet, e.position);
        if (distance < 0.5f) {
            return true;
        }
        const nu::Vec3 dir = flatDir(feet, e.position);
        // Ground he can run over, and nothing in the way at the height of his shins.
        return groundReach(feet, dir, distance) >= distance - 0.5f &&
               !physics().raycast(feet + nu::Vec3{0.0f, 0.5f, 0.0f}, dir, distance - 0.4f, blocksShots);
    });
}

void GameApp::tryFinisher() {
    const int target = finisherTarget();
    if (target < 0) {
        return;
    }
    Enemy& e = enemies_[static_cast<size_t>(target)];
    const nu::Vec3 pos = character().position();
    const float distance = flatDistance(pos, e.position);

    Finisher f;
    f.target = target;
    f.move = &finisherMove(e.type);
    const float gap = f.move->gap;
    f.dir = distance > 0.05f ? flatDir(pos, e.position) : playerFlatForward();
    f.from = e.position;
    f.fromYaw = e.yaw;
    f.stand = distance > gap ? e.position - f.dir * gap : pos;
    if (distance < gap) {
        // Too close for the clips: he shoves it out to arm's length, or steps back if it stands against a wall.
        const float push = gap - distance;
        const nu::Vec3 to = e.position + f.dir * (push + 0.3f);
        if (groundReach(e.position, f.dir, push + 0.3f) < push || (nav_.valid() && !nav_.isWalkable({to.x, to.z}))) {
            f.stand = e.position - f.dir * gap;
        }
    }

    // The camera swings round to his right if there is room for it there.
    const float side = glm::degrees(std::atan2(f.dir.z, f.dir.x)) - kViewTurn;
    const nu::Vec3 back = -nu::Vec3{std::cos(glm::radians(side)), 0.0f, std::sin(glm::radians(side))};
    const nu::Vec3 eye = nu::Vec3{f.stand.x, pos.y, f.stand.z} + nu::Vec3{0.0f, 0.6f, 0.0f};
    if (!physics().raycast(eye, back, kViewClear, blocksCamera)) {
        finisherViewTurn_ = wrapDegrees(side - camera().yaw);
        // Further round for the slam, unless something as low as a terrace would then stand in front of it.
        const float low = glm::radians(side - kViewTurnDown);
        const nu::Vec3 imp = nu::Vec3{f.stand.x, pos.y - kPlayerFootOffset + 0.6f, f.stand.z} + f.dir * gap;
        const bool room = !physics().raycast(imp, -nu::Vec3{std::cos(low), 0.0f, std::sin(low)}, kViewClear, blocksCamera);
        finisherViewTurnDown_ = room ? kViewTurnDown : 0.0f;
    } else {
        finisherViewTurn_ = 0.0f;
    }
    finisherViewDir_ = f.dir;
    finisherViewLow_ = e.type == EnemyType::Hellhound ? kViewLow : 0.0f;
    player_.finisher = f;
    player_.finisherPress = 0.0f;

    e.finisherTime = 0.0f;
    e.aggroed = true;
    e.ai = EnemyAiState::Engage;
    e.windingUp = false;
    e.lungeTimer = e.recoverTimer = e.yawRate = e.lookYaw = 0.0f;
    e.windupTimer = e.windupFlashTimer = e.staggerTimer = e.spitTimer = e.hitFlashTimer = 0.0f;
    e.burnStacks.clear();
    e.path.clear();

    playerAnim_.triggerFinisher(f.move->clip);
    sounds_.play(Sfx::Dash, 0.6f);
    motes_.puffAsh(pos - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f}, 12);
    NU_GAME_INFO("Finisher: {} from {:.1f} m", archetype(e).name, distance);
}

void GameApp::driveFinisher() {
    Finisher& f = player_.finisher;
    if (!f.active()) {
        return;
    }
    // Rooted, except for the charge: whatever is left of the way, in whatever is left of the time.
    f.speed = 0.0f;
    nu::Vec3 wish{0.0f};
    if (hitstopTimer_ <= 0.0f && f.time < f.move->grab) {
        const nu::Vec3 pos = character().position();
        const float left = flatDistance(pos, f.stand);
        if (left > 0.01f) {
            wish = flatDir(pos, f.stand);
            f.speed = left / std::max(f.move->grab - f.time, nu::kFixedDt);
        }
    }
    moveOverride_ = wish;
}

void GameApp::abortFinisher(const char* why) {
    const Finisher f = player_.finisher;
    player_.finisher = Finisher{};
    if (!f.active()) {
        return;
    }
    drainEmbers_.clear();
    NU_GAME_INFO("Finisher ended early ({}) at {:.2f} s", why, f.time);
    Enemy& e = enemies_[static_cast<size_t>(f.target)];
    if (f.time < f.move->letGo) {
        e.finisherTime = -1.0f; // it drops where it hangs: on its feet, or into its death
        e.position.y = terrain_.surfaceHeight(e.position);
        if (e.alive) {
            staggerEnemy(e, kDropStagger);
        } else {
            e.deathTime = 0.0f;
        }
    }
}

void GameApp::updateFinisher(float dt) {
    if (player_.regen.left > 0.0f && run_.hp > 0.0f) {
        run_.hp = std::min(run_.maxHp, run_.hp + player_.regen.step(dt));
        player_.healGlow = std::max(player_.healGlow, player_.regen.glow);
    }
    player_.healGlow = std::max(0.0f, player_.healGlow - 1.6f * dt);
    updateDrainEmbers(dt);

    Finisher& f = player_.finisher;
    if (!f.active()) {
        player_.finisherPrompt = finisherTarget();
        return;
    }
    player_.finisherPrompt = -1;
    Enemy& e = enemies_[static_cast<size_t>(f.target)];
    if (!f.killed && !e.alive) { // removed by something else
        playerAnim_.dropFinisher();
        abortFinisher("target gone");
        return;
    }
    const FinisherMove& move = *f.move;
    const bool hound = e.type == EnemyType::Hellhound;
    const float before = f.time;
    f.time += dt;
    const nu::Vec3 pos = character().position();

    if (crossed(move.grab, before, f.time)) {
        if (flatDistance(pos, f.stand) > 0.6f) {
            playerAnim_.dropFinisher();
            abortFinisher("blocked");
            return;
        }
        sounds_.play(Sfx::FinisherGrab);
        cameraFeel_.shake(tuning_.feel.shakeFinisher * 0.4f);
        motes_.puffAsh(pos - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f}, 10);
    }

    // Its place in the paired clips is an arm's length in front of him; it is dragged there while he
    // charges, and ends on whatever ground is under it. A Hellhound never leaves the ground.
    if (f.time < move.letGo) {
        const nu::Vec3 paired = pos - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f} + f.dir * move.gap;
        const float in = smooth(f.time, 0.0f, move.grab);
        e.position = glm::mix(f.from, paired, in);
        e.position.y = glm::mix(e.position.y, terrain_.surfaceHeight(e.position), hound ? 1.0f : smooth(f.time, move.handUntil, move.groundFrom));
        const float turn = std::remainder(yawOf(-f.dir) - f.fromYaw, 2.0f * kPi);
        e.yaw = f.fromYaw + turn * in;
    }

    const auto target = static_cast<size_t>(f.target);
    if (crossed(move.blow, before, f.time)) {
        f.killed = true;
        const nu::Vec3 chest = enemyAnim_.core(target);
        killEnemy(e);
        player_.regen = finisherHeal(e.type, run_.maxHp, tuning_.finisher);
        if (const float gain = std::min(player_.regen.left, run_.maxHp - run_.hp); gain >= 1.0f && settings_.showDamageNumbers) {
            damageNumbers_.push_back({pos + nu::Vec3{0.0f, 1.15f, 0.0f}, gain, 0.0f, 1.3f, true});
        }
        NU_GAME_INFO("Finisher: +{:.0f} HP (from {:.0f} / {:.0f})", player_.regen.left, run_.hp, run_.maxHp);
        sounds_.play(Sfx::FinisherBlow);
        sounds_.play(Sfx::FinisherHeal, hound ? 0.35f : 1.0f);
        hitMarker_ = 1.0f;
        hitstopTimer_ = std::max(hitstopTimer_, tuning_.feel.hitstopFinisher);
        cameraFeel_.shake(tuning_.feel.shakeFinisher * 0.8f);
        if (hound) { // the fist goes down into it: what is in there comes back up
            motes_.puffAsh({chest.x, terrain_.surfaceHeight(chest), chest.z}, 20);
            burstImp(chest, {0.0f, 0.8f, 0.0f}, 26, false);
        } else {
            burstImp(chest, f.dir, 34);
            burstImp(chest, -f.dir, 10);
            burstSparks(chest);
        }
    }
    // What burnt in the Imp streams over to him while it still hangs there. In a Hellhound only the eyes did.
    if (hound ? crossed(move.blow + 0.06f, before, f.time) : f.killed && f.time < move.rip + 0.1f) {
        emitDrainEmbers(enemyAnim_.core(target), hound ? 4 : 1);
    }
    if (crossed(move.rip, before, f.time)) {
        burstImp(enemyAnim_.core(target), -f.dir + nu::Vec3{0.0f, 0.4f, 0.0f}, 14, !hound);
    }
    if (crossed(move.ground, before, f.time)) {
        nu::Vec3 at = enemyAnim_.core(target);
        at.y = terrain_.surfaceHeight(at);
        sounds_.play(Sfx::FinisherSlam, hound ? 0.6f : 1.0f);
        cameraFeel_.shake(tuning_.feel.shakeFinisher * (hound ? 0.6f : 1.0f));
        motes_.puffAsh(at, hound ? 18 : 34);
        if (!hound) {
            burstImp(at + nu::Vec3{0.0f, 0.1f, 0.0f}, nu::Vec3{0.0f, 1.0f, 0.0f}, 22);
            addScorchMark(at, 0.8f);
        }
    }
    if (f.time >= move.free) {
        f = Finisher{};
    }
}

void GameApp::pinFinisherTarget() {
    const Finisher& f = player_.finisher;
    if (!f.active() || f.time >= f.move->letGo) {
        return;
    }
    // The clips fit each other to the centimetre on flat ground. This takes up what is left over: his way of
    // stopping, a slope, a blend. On the way down the ground decides the height, not the hand.
    const float in = smooth(f.time, 0.4f * f.move->grab, f.move->grab);
    const float height = in * f.move->lift * (1.0f - smooth(f.time, f.move->handUntil, f.move->groundFrom));
    enemyAnim_.pinVictim(static_cast<size_t>(f.target), playerAnim_.gripPoint(), {in, height, in});
}

void GameApp::burstImp(const nu::Vec3& at, const nu::Vec3& dir, int count, bool burning) {
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    for (int i = 0; i < count && impactParticles_.size() < 400; ++i) {
        ImpactParticle p;
        p.position = at + nu::Vec3{unit(rng_), unit(rng_), unit(rng_)} * 0.07f;
        p.velocity = dir * (4.2f + 2.6f * unit(rng_)) + nu::Vec3{unit(rng_), 0.9f + unit(rng_), unit(rng_)} * 1.7f;
        // Mostly ink, with what was burning inside it.
        p.lava = burning && i % 3 == 2;
        p.ink = !p.lava;
        p.scale = p.lava ? 0.07f + 0.03f * unit(rng_) : 0.030f + 0.016f * unit(rng_);
        p.lifetime = 0.55f + 0.2f * unit(rng_);
        impactParticles_.push_back(p);
    }
}

void GameApp::emitDrainEmbers(const nu::Vec3& from, int count, float seconds) {
    std::uniform_real_distribution<float> unit(-1.0f, 1.0f);
    for (int i = 0; i < count && drainEmbers_.size() < 160; ++i) {
        DrainEmber p;
        p.position = from + nu::Vec3{unit(rng_), unit(rng_), unit(rng_)} * 0.16f;
        p.velocity = nu::Vec3{unit(rng_) * 2.2f, 1.4f + 1.4f * unit(rng_), unit(rng_) * 2.2f};
        p.lifetime = seconds + 0.10f * unit(rng_);
        p.size = 0.030f + 0.012f * unit(rng_);
        drainEmbers_.push_back(p);
    }
}

void GameApp::updateDrainEmbers(float dt) {
    // Thrown out loosely, then pulled into the core of his chest, harder the longer they fly.
    if (drainEmbers_.empty()) {
        return;
    }
    const auto vents = playerAnim_.vents();
    const nu::Vec3 core = (vents[0] + vents[1]) * 0.5f - nu::Vec3{0.0f, 0.15f, 0.0f}; // between his shoulders
    std::erase_if(drainEmbers_, [&](DrainEmber& p) {
        p.age += dt;
        const float pull = std::min(1.0f, p.age / p.lifetime);
        p.velocity += (core - p.position) * (170.0f * pull * dt);
        p.velocity *= std::max(0.0f, 1.0f - (2.0f + 8.0f * pull) * dt);
        p.position += p.velocity * dt;
        return p.age >= p.lifetime * 1.3f || glm::length(core - p.position) < 0.28f;
    });
}

void GameApp::drawFinisherFx(nu::RenderScene& scene) {
    const SpriteView sprites(camera(), envArt_.sprite());
    for (const DrainEmber& p : drainEmbers_) {
        const float heat = std::clamp(std::min(6.0f * p.age, 5.0f * (1.3f * p.lifetime - p.age)) / p.lifetime, 0.0f, 1.0f);
        appendStreak(sprites, p.position - p.velocity * renderBack_, p.velocity * 0.016f, p.size,
                     nu::Vec3{6.0f, 1.7f, 0.18f} * heat, scene.draws);
    }
    // The heat in his grip, then in his chest as it arrives.
    const Finisher& f = player_.finisher;
    if (f.active()) {
        const float squeeze = smooth(f.time, f.move->grab, f.move->blow) * (1.0f - smooth(f.time, f.move->blow, f.move->letGo - 0.1f));
        const nu::Vec3 chest = enemyAnim_.core(static_cast<size_t>(f.target));
        const float heat = f.move == &kImpFinisher ? 5.0f : 1.2f;
        scene.pointLights.push_back({chest, 3.2f, {1.0f, 0.36f, 0.07f}, heat * squeeze});
    }
    if (player_.healGlow > 0.0f) {
        scene.pointLights.push_back({playerRenderPosition() + nu::Vec3{0.0f, 0.5f, 0.0f}, 4.2f, {1.0f, 0.45f, 0.10f},
                                     5.0f * player_.healGlow});
    }
}

void GameApp::updateFinisherView(float dt) {
    heldFinisherView_ = finisherView_;
    heldFinisherDown_ = finisherDown_;
    if (player_.finisher.active()) {
        finisherView_ = finisherView(*player_.finisher.move, player_.finisher.time);
        finisherDown_ = smooth(player_.finisher.time, player_.finisher.move->ground - 0.36f, player_.finisher.move->ground);
    } else {
        finisherView_ = std::max(0.0f, finisherView_ - dt / 0.35f); // cut short
    }
}

void GameApp::applyFinisherView(float alpha) {
    const float w = glm::mix(heldFinisherView_, finisherView_, alpha);
    if (w <= 0.0f || finisherViewTurn_ == 0.0f) {
        return;
    }
    // Only the picture: the simulation keeps aiming from its own camera.
    nu::Camera& cam = camera();
    const float down = glm::mix(heldFinisherDown_, finisherDown_, alpha);
    const float reach = std::min(cameraReach_.reach(), cam.distance());
    cam.yaw += (finisherViewTurn_ - finisherViewTurnDown_ * down) * w;
    const float pitch = glm::mix(kViewPitch, kViewPitchDown, down);
    cam.pitch += (pitch - cam.pitch) * w;
    cam.setPivot(kPlayerShoulderAboveCenter + glm::mix(0.25f, 0.05f - finisherViewLow_, w), glm::mix(kCameraShoulder, kViewShoulder, w), 0.15f);
    cam.setTarget(cameraTarget() + finisherViewDir_ * (0.5f * kImpFinisher.gap * w));
    float distance = glm::mix(reach, kViewDistance, w);
    if (const auto hit = physics().raycast(cam.pivot(), -cam.forward(), distance + 0.35f, blocksCamera)) {
        distance = std::min(distance, std::max(0.6f, hit->distance - 0.35f));
    }
    cam.setMaxDistance(distance);
}

} // namespace nine
