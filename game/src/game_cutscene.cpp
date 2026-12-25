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
#include <cmath>
#include <cstdio>

namespace nine {
namespace {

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
        if (crossed(kBridgeLetsGo)) {
            sounds_.play(Sfx::GateOpen);
        }
        if (crossed(kBridgeLandsAt)) {
            bridgeLands();
        }
        encounter_.bridgeTime = c.time;
    } else if (c.kind == CutsceneKind::Wardens) {
        length = kDenLength;
        if (crossed(kChainsFall)) {
            sounds_.play(Sfx::BreakIron);
        }
        // The den is outside the nav grid. Follow the authored tracks until both feet are in the yard.
        for (Enemy& enemy : enemies_) {
            if (enemy.type == EnemyType::Warden) {
                const size_t i = enemy.warden.mirrored ? 1 : 0;
                enemy.position = glm::mix(arena_.den.inside[i], enemy.spawnPosition, denProgress(c.time));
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
    runDevAbilityPlan(dt);
    worldMoved_ = true;

    if (c.skipped >= 0.0f) {
        c.skipped += dt;
    }
    if (c.skipped >= kSceneFade || c.time >= length) {
        finishCutscene();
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
        screenFade_ = 1.0f;
    } else if (cutscene_.kind == CutsceneKind::Wardens) {
        for (Enemy& enemy : enemies_) {
            if (enemy.type == EnemyType::Warden) {
                enemy.position = enemy.spawnPosition; // a skip lands them at exactly the same marks
                enemy.riseTimer = 0.0f;
                keepEnemyOnGround(enemy);
            }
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
