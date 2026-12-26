// The Wardens entering from the den, then the two scenes at the wall, the gate opening once the arena is cleared, and the way through it, where Sun-Glint
// Vale dissolves around him (LORE.md, Arena I). The shots are in cutscene.cpp; this plays them. The world keeps
// running, he is not steered, and nothing can hurt him.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "nu/core/log.hpp"
#include "ui/menus.hpp"
#include "ui/theme.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace nine {
namespace {

constexpr size_t kWardenJoints = 12; ///< EnemyAnimator::embers.
constexpr std::array<float, 11> kEmergeSteps{0.70f, 1.40f, 2.10f, 2.62f, 3.72f, 4.70f, 5.42f, 6.13f, 6.83f, 7.50f, 7.75f}; ///< footfalls() in emerge.py
constexpr float kCloseToLens = 3.5f; ///< Nearer to the gate's camera than this he is left out of the picture (m).

// Short UI lines; the story is in LORE.md.
constexpr const char* kGateTitle = "THE GATE OPENS";
constexpr const char* kGateLine = "\"Go on, exile. I counted every one.\"";
constexpr const char* kValeTitle = "SUN-GLINT VALE";

} // namespace

void GameApp::startCutscene(CutsceneKind kind) {
    closeSkillTree();
    screen_ = AppScreen::Cutscene;
    gameplayActive_ = false;
    cutscene_ = Cutscene{};
    cutscene_.kind = kind;
    dropBonds();
    if (kind == CutsceneKind::Vale) {
        // Whatever he was doing is over: he walks.
        if (dashActive()) {
            endDash("the vale");
        }
        player_.windups.clear();
        player_.braceTimer = player_.barrierTimer = player_.barrierHp = 0.0f;
        player_.ultTimer = player_.ultWindup = player_.ultHold = 0.0f;
        if (player_.reloading) {
            player_.reloading = false;
            player_.reloadTimer = 0.0f;
        }
        const nu::Vec3 v = character().velocity();
        cutscene_.cameAt = std::min(glm::length(nu::Vec2{v.x, v.z}), kPlayerRunSpeed);
        cutscene_.swing = std::abs(std::remainder(camera().yaw + 90.0f, 360.0f)) < 70.0f;
    }
    NU_GAME_INFO("Cutscene: {}", kind == CutsceneKind::Bridge ? "the bridge comes down"
                              : kind == CutsceneKind::Wardens ? "the Wardens emerge"
                              : kind == CutsceneKind::Gate ? "the gate opens" : "Sun-Glint Vale");
}

void GameApp::updateCutscene(float dt) {
    Cutscene& c = cutscene_;
    const float before = c.time;
    c.time += dt;
    const auto crossed = [&](float at) { return before < at && c.time >= at; };

    // Not the mouse button, unlike the intro: he may still be firing.
    bool skip = input().consumeKeyPressed(nu::Key::Enter);
    skip |= consumeActionPressed(Action::Ultimate);
    skip |= consumeActionPressed(Action::Barrier);
    if (skip) {
        skipCutscene();
    }

    nu::Vec3 wish{0.0f};
    float length = 0.0f;
    if (c.kind == CutsceneKind::Bridge) {
        length = kBridgeLength;
        encounter_.bridgeTime = c.time;
        bridgeBeats(before, c.time);
        encounter_.bridgeTime = c.time; // bridgeLands() has set it to the end
    } else if (c.kind == CutsceneKind::Wardens) {
        length = kDenLength;
        // The den is outside the nav grid: the clip knows the way until both feet are in the yard.
        for (Enemy& enemy : enemies_) {
            if (enemy.type == EnemyType::Warden) {
                const float t = emergeTime(c.time, enemy.warden.mirrored);
                emergeBeats(enemy, t);
                enemy.warden.emergeTime = t;
                enemy.position = nu::Vec3{arena_.den.frame() * nu::Vec4{emergeSpot(t, twinSide(enemy.warden.mirrored)), 1.0f}};
            }
        }
    } else if (c.kind == CutsceneKind::Gate) {
        length = gateSceneLength(tuning_.encounter.gateOpenSeconds);
        if (crossed(kGateMoves)) {
            encounter_.gateMoving = true;
            sounds_.play(Sfx::GateOpen);
        }
    } else {
        length = kValeLength;
        if (const float speed = valeWalkSpeed(c.time, c.cameAt); speed > 0.25f) {
            wish = glm::normalize(nu::Vec3{-0.9f * character().position().x, 0.0f, -1.0f}); // onto the middle of the path
            character().setMoveSpeedMultiplier(speed / kPlayerRunSpeed);
        }
        if (crossed(kValeFrontCut)) {
            c.frontFeet = character().position() - nu::Vec3{0.0f, kPlayerFootOffset, 0.0f};
            camera().yaw = -90.0f; // his own view, for when he gets it back
            camera().pitch = kCameraPitch;
            camera().setDistance(kCameraDistance);
        }
        encounter_.valeLeft = valeSceneLeft(c.time);
    }

    character().update(dt, wish, false);
    camera().setTarget(character().position());
    updateCameraCollision(dt);
    updateEncounter(dt);
    updateFootsteps();
    if (c.kind != CutsceneKind::Bridge) { // there he may be in the middle of a fight: it waits
        updateEnemyAi(dt);                // the last bodies come to rest
        updateProjectiles(dt);
    }
    updateLavaWaves(dt);
    updateZonesAndBurns(dt);
    updateVfx(dt);
    updateBreakables(dt);
    updateDamageNumbers(dt);
    updatePlayerAnimation(dt);
    enemyAnim_.update(dt, enemies_, tuning_);
    updateDenChains(dt);
    updateBridgeChains(dt);
    runDevAbilityPlan(dt);
    worldMoved_ = true;

    if (c.skipped >= 0.0f) {
        c.skipped += dt;
    }
    if (c.skipped >= kSceneFade || c.time >= length) {
        finishCutscene();
    }
}

/// What is heard and thrown up as he works, `t` seconds into the clip (it was `emergeTime` a tick ago).
void GameApp::emergeBeats(const Enemy& warden, float t) {
    const float before = warden.warden.emergeTime;
    const auto crossed = [&](float at) { return before < at && t >= at; };
    const size_t index = static_cast<size_t>(&warden - enemies_.data());
    const nu::Vec3 notch = enemyAnim_.axeNotch(index).value_or(warden.position + nu::Vec3{0.0f, 3.5f, 0.0f});
    for (const float step : kEmergeSteps) {
        if (crossed(step)) {
            sounds_.playAt(Sfx::Step, warden.position);
        }
    }
    if (crossed(kEmergeHook + 0.08f)) {
        sounds_.playAt(Sfx::SnareCatch, notch);
    }
    if (crossed(kEmergeBreaks[0] + 0.18f)) {
        sounds_.playAt(Sfx::SnareStrain, notch);
    }
    if (crossed(kEmergeBites)) {
        const nu::Vec3 bite = enemyAnim_.axeBite(index).value_or(warden.position);
        sounds_.playAt(Sfx::BruteSlam, bite);
        abilityFx_.smash({bite.x, 0.03f, bite.z}, nu::Vec3{0.0f, 1.0f, 0.0f}, arena_.den.facing, 0.8f, 0.0f);
        motes_.puffAsh(bite + nu::Vec3{0.0f, 0.1f, 0.0f}, 14);
    }
}

void GameApp::updateDenChains(float dt) {
    if (testEnemy_) {
        return;
    }
    const nu::Mat4 frame = arena_.den.frame();
    const nu::Mat4 home = glm::inverse(frame);
    const auto local = [&](const nu::Vec3& at) { return nu::Vec3{home * nu::Vec4{at, 1.0f}}; };
    std::array<DenChains::Hauler, 2> twins{};
    std::vector<DenChains::Body> bodies;
    if (screen_ == AppScreen::Cutscene && cutscene_.kind == CutsceneKind::Wardens) {
        for (size_t i = 0; i < enemies_.size(); ++i) {
            const Enemy& enemy = enemies_[i];
            if (enemy.type != EnemyType::Warden) {
                continue;
            }
            if (const auto notch = enemyAnim_.axeNotch(i)) {
                twins[enemy.warden.mirrored ? 1 : 0] = {local(*notch), enemy.warden.emergeTime};
            }
            if (const auto joints = enemyAnim_.embers(i); joints.size() == kWardenJoints) { // head, chest, spine, pelvis, pauldrons ...
                bodies.push_back({local(joints[3]), local(joints[1]), 0.80f});
                bodies.push_back({local(joints[1]), local(joints[0]), 0.50f});
                bodies.push_back({local(joints[4]), local(joints[5]), 0.45f});
                bodies.push_back({local(joints[8]), local(joints[10]), 0.32f});
                bodies.push_back({local(joints[9]), local(joints[11]), 0.32f});
            }
        }
    }
    for (const DenChains::Break& b : denChains_.step(dt, twins, bodies)) {
        const nu::Vec3 at{frame * nu::Vec4{b.at, 1.0f}};
        sounds_.playAt(b.chain == 0 ? Sfx::SnareBreak : Sfx::BreakIron, at);
        abilityFx_.snap(at, arena_.den.facing, b.chain == 0 ? 0.8f : 1.3f, 0.0f);
    }
}

void GameApp::skipCutscene() {
    if (screen_ == AppScreen::Cutscene && cutscene_.skipped < 0.0f && cutscene_.time > kSceneSkipDelay) {
        cutscene_.skipped = 0.0f;
    }
}

void GameApp::finishCutscene() {
    const bool skipped = cutscene_.skipped >= 0.0f;
    if (cutscene_.kind == CutsceneKind::Bridge) {
        setBridge(true);
        if (skipped) {
            settleBridgeChains();
        }
        screenFade_ = 1.0f;
    } else if (cutscene_.kind == CutsceneKind::Wardens) {
        for (Enemy& enemy : enemies_) {
            if (enemy.type == EnemyType::Warden) {
                enemy.position = enemy.spawnPosition; // a skip lands them at exactly the same marks
                enemy.riseTimer = 0.0f;
                enemy.warden.emergeTime = -1.0f;
                keepEnemyOnGround(enemy);
            }
        }
        if (skipped) {
            denChains_.tearDown();
        }
        camera().yaw = lookFrom(character().position(), arena_.den.mouth, kCameraFov).yaw;
        camera().pitch = kCameraPitch;
        screenFade_ = 1.0f;
    } else if (cutscene_.kind == CutsceneKind::Gate) {
        encounter_.gateMoving = true;
        if (skipped) {
            encounter_.gateOpen = 1.0f;
        }
        screenFade_ = 1.0f; // black already; now his own view again, as he left it
    } else {
        encounter_.valeLeft = 0.0f;
        if (skipped) { // to where he would have stopped
            const nu::Vec3 at{0.0f, 0.0f, arena_.gateCenter.z - valeWalkLength()};
            character().setPosition({at.x, terrain_.surfaceHeight(at) + kPlayerFootOffset + 0.02f, at.z});
            camera().yaw = -90.0f;
            camera().pitch = kCameraPitch;
            camera().setDistance(kCameraDistance);
            camera().setTarget(character().position());
            cameraReach_ = CameraReach{};
            playerAnim_.reset(playerAnimInput());
            bodyFire_.reset();
            screenFade_ = 1.0f;
        }
    }
    screen_ = AppScreen::Playing;
    gameplayActive_ = true;
    // As after the intro: the key that skipped must not also cast.
    input().clearPressedLatches();
    abilityInputLockout_ = kIntroAbilityLockout;
    requireFireRelease_ = true;
    NU_GAME_INFO("Cutscene {} after {:.1f}s", skipped ? "skipped" : "over", cutscene_.time);
}

CutsceneFrame GameApp::cutsceneFrame(float back) {
    const Cutscene& c = cutscene_;
    const float t = std::max(0.0f, c.time - back);
    const nu::Vec3 foot{0.0f, kPlayerFootOffset, 0.0f};
    if (c.kind == CutsceneKind::Bridge) {
        const float yaw = glm::radians(drawbridge()->yaw);
        CutsceneFrame f = bridgeSceneFrame(t, drawbridge()->position, {std::sin(yaw), 0.0f, std::cos(yaw)});
        f.black = c.skipped < 0.0f ? f.black : std::max(f.black, std::clamp((c.skipped - back) / kSceneFade, 0.0f, 1.0f));
        return f;
    }
    CutsceneFrame f = c.kind == CutsceneKind::Wardens
                          ? denSceneFrame(t, arena_.den.mouth, arena_.den.facing)
                          : c.kind == CutsceneKind::Gate
                          ? gateSceneFrame(t, {arena_.gateCenter.x, 0.0f, arena_.gateCenter.z}, tuning_.encounter.gateOpenSeconds)
                          : valeSceneFrame(t, playerRenderPosition() - foot, c.frontFeet, c.swing);
    if (c.skipped >= 0.0f) {
        f.black = std::max(f.black, std::clamp((c.skipped - back) / kSceneFade, 0.0f, 1.0f));
    }
    return f;
}

void GameApp::applyCutsceneView(float back) {
    camera().setMaxDistance(cameraReach_.reach());
    camera().update();
    CutsceneFrame f = cutsceneFrame(back);
    const ShotPose own{camera().position(), camera().yaw, camera().pitch, kCameraFov};
    ShotPose pose = mixPose(f.pose, own, f.own);
    if (cutscene_.kind == CutsceneKind::Gate && f.own <= 0.0f) { // tons of iron, going down
        const float moving = std::clamp(8.0f * std::min(encounter_.gateOpen, 1.0f - encounter_.gateOpen), 0.0f, 1.0f);
        const float t = cutscene_.time - back;
        pose.pitch += 0.07f * moving * (std::sin(t * 47.0f) + 0.6f * std::sin(t * 71.0f + 1.0f));
        pose.yaw += 0.05f * moving * (std::sin(t * 39.0f + 2.0f) + 0.6f * std::sin(t * 63.0f));
    }
    if (cutscene_.kind == CutsceneKind::Wardens) { // each chain as it goes, then the axes in the stone
        const auto hit = [&](float at, float hard) {
            const float t = cutscene_.time - back - kSceneFade - at;
            pose.pitch += t > 0.0f ? hard * std::exp(-7.0f * t) * std::sin(t * 58.0f) : 0.0f;
            pose.yaw += t > 0.0f ? 0.6f * hard * std::exp(-7.0f * t) * std::sin(t * 47.0f + 1.0f) : 0.0f;
        };
        for (const float late : {0.0f, kTwinBehind}) {
            hit(kEmergeBreaks[0] + late, 0.12f);
            hit(kEmergeBreaks[1] + late, 0.25f);
            hit(kEmergeBites + late, 0.45f);
        }
    }
    if (cutscene_.kind == CutsceneKind::Bridge) { // 20 tons of oak
        const float t = cutscene_.time - back - kBridgeLandsAt;
        const float hit = t > 0.0f ? std::exp(-3.5f * t) : 0.0f;
        pose.pitch += 0.9f * hit * std::sin(t * 41.0f);
        pose.yaw += 0.5f * hit * std::sin(t * 33.0f + 1.0f);
    }
    camera().setMode(nu::CameraMode::Free);
    camera().setPosition(pose.eye);
    camera().yaw = pose.yaw;
    camera().pitch = pose.pitch;
    camera().roll = 0.0f;
    camera().setFovY(pose.fov);
    camera().update();
    cutsceneHidesHim_ = (cutscene_.kind == CutsceneKind::Wardens && f.own == 0.0f) ||
                         ((cutscene_.kind == CutsceneKind::Gate || cutscene_.kind == CutsceneKind::Bridge) && glm::distance(playerRenderPosition(), pose.eye) < kCloseToLens);
}

void GameApp::drawCutsceneOverlay() {
    const CutsceneFrame f = cutsceneFrame(renderBack_);
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    const float bar = size.y * 0.09f * f.bars; // as the intro's
    if (f.title > 0.0f) {
        ui::HudModel m;
        m.banner = cutscene_.kind == CutsceneKind::Bridge ? "THE BRIDGE IS DOWN"
                 : cutscene_.kind == CutsceneKind::Wardens ? "THE UNBOUND WARDENS"
                 : cutscene_.kind == CutsceneKind::Gate ? kGateTitle : kValeTitle;
        m.bannerSub = cutscene_.kind == CutsceneKind::Gate ? kGateLine : nullptr;
        m.bannerAlpha = f.title;
        m.bannerY = f.titleY;
        m.bannerScene = true;
        m.bannerShade = cutscene_.kind == CutsceneKind::Vale ? 0.0f : 0.58f;
        hud_.drawBanner(dl, m, gui());
    }
    ui::drawScreenFade(f.black);
    dl->AddRectFilled({0.0f, 0.0f}, {size.x, bar}, IM_COL32(0, 0, 0, 255));
    dl->AddRectFilled({0.0f, size.y - bar}, {size.x, size.y}, IM_COL32(0, 0, 0, 255));
    const float hint = cutscene_.skipped >= 0.0f ? 0.0f : std::clamp((cutscene_.time - 1.0f) / 0.8f, 0.0f, 1.0f) * f.bars * (1.0f - f.black);
    if (hint > 0.0f) {
        const float px = std::max(14.0f, size.y * 0.017f);
        const std::string label = actionKeyLabels_[static_cast<size_t>(Action::Ultimate)] + "  -  skip";
        ui::textCentered(dl, ui::fonts().semibold, px, size.x * 0.5f, size.y - bar * 0.5f - px * 0.5f,
                         IM_COL32(200, 190, 170, static_cast<int>(150.0f * hint)), label.c_str());
    }
}

} // namespace nine
