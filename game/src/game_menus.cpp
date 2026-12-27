// Menus and HUD glue: main / pause / death / settings, intro overlay, UI sounds, menu camera.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"
#include "arena_dressing.hpp"
#include "arena_greybox.hpp"
#include "procgen.hpp"
#include "props.hpp"
#include "ui/menus.hpp"
#include "ui/theme.hpp"
#include "nu/assets/texture_loader.hpp"
#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"

#include <imgui.h>
#include <imgui_impl_vulkan.h>
#include <imgui_internal.h> // ImGui::GetHoveredID (menu hover sound)

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <limits>
#include <optional>

namespace nine {

float GameApp::gui() const {
    return std::clamp(devGui_ > 0.0f ? devGui_ : settings_.guiScale, 0.75f, 2.5f);
}

void GameApp::playUiBack() {
    sounds_.play(Sfx::UiBack);
    uiBackPlayed_ = true; // the click that pressed BACK doesn't also confirm
}

void GameApp::updateUiSounds() {
    // Hover: when the pointer moves onto another widget (menus, settings, skill tree, editor).
    const ImGuiID hovered = ImGui::IsAnyItemHovered() ? ImGui::GetHoveredID() : 0;
    uiHoverCooldown_ = std::max(0.0f, uiHoverCooldown_ - ImGui::GetIO().DeltaTime);
    if (hovered != 0 && hovered != uiHoveredId_ && uiHoverCooldown_ <= 0.0f) {
        sounds_.play(Sfx::UiHover);
        uiHoverCooldown_ = 0.06f;
    }
    uiHoveredId_ = hovered;
    if (!uiBackPlayed_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsAnyItemHovered()) {
        sounds_.play(Sfx::UiConfirm);
    }
    uiBackPlayed_ = false;
}

void GameApp::drawIntroOverlay() {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    // Letterbox bars slide away as control nears.
    const float bars = 1.0f - std::clamp((introTime_ - (kIntroDuration - 1.2f)) / 1.0f, 0.0f, 1.0f);
    const float barH = size.y * 0.09f * bars;
    dl->AddRectFilled({0.0f, 0.0f}, {size.x, barH}, IM_COL32(0, 0, 0, 255));
    dl->AddRectFilled({0.0f, size.y - barH}, {size.x, size.y}, IM_COL32(0, 0, 0, 255));
    const float hint = std::clamp((introTime_ - 1.0f) / 0.8f, 0.0f, 1.0f) * bars;
    if (hint > 0.0f) {
        const float px = std::max(14.0f, size.y * 0.017f);
        ui::textCentered(dl, ui::fonts().semibold, px, size.x * 0.5f, size.y - barH * 0.5f - px * 0.5f,
                         IM_COL32(200, 190, 170, static_cast<int>(150.0f * hint)), "SPACE  -  skip");
    }
}

void GameApp::drawMainMenu() {
    constexpr float kLastWords = 10.0f;
    if (runOver_ >= kLastWords) {
        runOver_ = -1.0f;
    }
    if (runOver_ >= 0.0f) { // he jumped: there is no Arena III to land in yet
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        const float shown = std::clamp(runOver_ / 1.2f, 0.0f, 1.0f) * std::clamp((kLastWords - runOver_) / 1.5f, 0.0f, 1.0f);
        const float px = std::max(18.0f, vp->WorkSize.y * 0.05f);
        const float x = vp->WorkPos.x + vp->WorkSize.x * 0.68f;
        const float y = vp->WorkPos.y + vp->WorkSize.y * 0.42f;
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        const ImU32 dark = IM_COL32(4, 4, 6, static_cast<int>(190.0f * shown)); // a band that fades out to both sides
        for (const float to : {-9.5f, 9.5f}) {
            const bool left = to < 0.0f;
            dl->AddRectFilledMultiColor({left ? x + to * px : x, y - 0.7f * px}, {left ? x : x + to * px, y + 2.9f * px}, left ? 0 : dark, left ? dark : 0, left ? dark : 0, left ? 0 : dark);
        }
        ui::textCentered(dl, ui::fonts().heading, px, x, y, IM_COL32(226, 214, 190, static_cast<int>(255.0f * shown)), "VELMORA IS DEAD");
        ui::textCentered(dl, ui::fonts().semibold, 0.5f * px, x, y + 1.5f * px, IM_COL32(206, 196, 176, static_cast<int>(240.0f * shown)),
                         "The way goes on below. Arena III is not built yet.");
    }
    switch (ui::drawMainMenu(gui(), menuTime_)) {
    case ui::MainMenuAction::Play:
        startIntro(); // a new run opens on the shore; death -> retry goes straight back in
        break;
    case ui::MainMenuAction::Settings:
        openSettings(AppScreen::MainMenu);
        break;
    case ui::MainMenuAction::MapEditor:
        enterMapEditor();
        break;
    case ui::MainMenuAction::Quit:
        requestQuit();
        break;
    case ui::MainMenuAction::None:
        break;
    }
}

void GameApp::drawPauseMenu() {
    switch (ui::drawPauseMenu(gui())) {
    case ui::PauseAction::Resume:
        resumeGame();
        break;
    case ui::PauseAction::Settings:
        openSettings(AppScreen::Paused);
        break;
    case ui::PauseAction::MainMenu:
        enterMainMenu();
        break;
    case ui::PauseAction::None:
        break;
    }
}

void GameApp::drawDeathMenu() {
    switch (ui::drawDeathMenu(gui(), death_.shown, menuTime_, death_.place.c_str())) {
    case ui::DeathAction::Retry:
        startPlay();
        break;
    case ui::DeathAction::MainMenu:
        enterMainMenu();
        break;
    case ui::DeathAction::None:
        break;
    }
}

void GameApp::drawSettingsMenu() {
    const ui::ControlsView controlsView{capturingAction_, controlsNotice_.c_str()};
    const ui::SettingsResult result =
        ui::drawSettingsMenu(settings_, settingsTab_, gui(), settingsReturn_ == AppScreen::Paused, controlsView);
    if (result.volumeChanged) {
        applyVolumes();
    }
    if (result.sensitivityChanged) {
        input().setLookSensitivity(settings_.mouseSensitivity);
    }
    if (result.scaleChanged) {
        ui::applyStyle(gui());
    }
    if (result.fullscreenChanged) {
        window().setFullscreen(settings_.fullscreen);
    }
    // While a capture waits, clicks on the list (or Space / Enter through keyboard nav) are the
    // press being captured, not a new request.
    if (capturingAction_ < 0 && result.bindAction >= 0) {
        capturingAction_ = result.bindAction;
        captureArmed_ = false;
        controlsNotice_.clear();
        input().clearLastPress();
    }
    if (result.resetControls && capturingAction_ < 0) {
        settings_.controls = defaultInputBindings();
        applyControls();
        controlsNotice_ = "Controls reset to defaults.";
    }
    updateControlCapture();
    if (result.back && capturingAction_ < 0) {
        closeSettings();
    }
}

void GameApp::cancelControlCapture() {
    capturingAction_ = -1;
    captureArmed_ = false;
    input().clearLastPress();
}

void GameApp::updateControlCapture() {
    if (capturingAction_ < 0) {
        return;
    }
    if (screen_ != AppScreen::Settings || settingsTab_ != SettingsTab::Controls) {
        cancelControlCapture();
        return;
    }
    if (!captureArmed_) {
        // Ignore the click that opened the capture: arm once every mouse button is up.
        for (uint8_t b = 0; b < static_cast<uint8_t>(nu::MouseButton::Count); ++b) {
            if (input().mouseDown(static_cast<nu::MouseButton>(b))) {
                return;
            }
        }
        captureArmed_ = true;
        input().clearLastPress();
        return;
    }
    const std::optional<nu::InputBinding> press = input().takeLastPress();
    if (!press) {
        return;
    }
    if (*press == nu::InputBinding::key(nu::Key::Escape)) {
        cancelControlCapture();
        return;
    }
    if (isReservedBinding(*press)) {
        controlsNotice_ = std::string(nu::inputBindingName(*press)) + " is reserved. Press another key.";
        return; // keep waiting
    }
    const auto action = static_cast<Action>(capturingAction_);
    settings_.controls[action] = *press;
    applyControls();
    capturingAction_ = -1;
    const std::vector<Action> clash = conflictsWith(settings_.controls, action);
    controlsNotice_ = clash.empty() ? std::string{}
                                    : std::string(nu::inputBindingName(*press)) + " is also bound to " +
                                          actionName(clash.front()) + ".";
}

ui::HudModel GameApp::buildHudModel() {
    ui::HudModel m;
    m.hp = run_.hp;
    m.maxHp = run_.maxHp;
    m.barrierPct = barrierActive() ? player_.barrierHp / (run_.maxHp * tuning_.abilities.barrier.absorbFraction) : 0.0f;
    m.clipSize = tuning_.player.clipSize;
    m.shotsLeft = tuning_.player.clipSize - player_.shotsInClip;
    m.reloading = player_.reloading;
    const float duration = std::max(0.001f, player_.reloadDuration);
    m.reloadProgress = player_.reloading ? 1.0f - std::clamp(player_.reloadTimer / duration, 0.0f, 1.0f) : 0.0f;

    ui::AbilitySlot& melee = m.abilities[0];
    melee.key = actionKeyLabels_[static_cast<size_t>(Action::Melee)].c_str();
    melee.cooldown = player_.waveCharges > 0 ? 0.0f : player_.meleeCooldown; // usable while a charge is left
    melee.cooldownMax = tuning_.abilities.lavaWave.cooldown;
    melee.chargesMax = waveMaxCharges();
    melee.charges = player_.waveCharges;
    ui::AbilitySlot& dash = m.abilities[1];
    dash.key = actionKeyLabels_[static_cast<size_t>(Action::Dash)].c_str();
    dash.cooldown = player_.dashCooldown;
    dash.cooldownMax = tuning_.abilities.dash.cooldown;
    ui::AbilitySlot& barrier = m.abilities[2];
    barrier.key = actionKeyLabels_[static_cast<size_t>(Action::Barrier)].c_str();
    barrier.cooldown = player_.barrierCooldown;
    barrier.cooldownMax = tuning_.abilities.barrier.cooldown;
    barrier.active = barrierActive() ? player_.barrierTimer : 0.0f;
    barrier.activeMax = tuning_.abilities.barrier.duration;
    ui::AbilitySlot& ult = m.abilities[3];
    ult.key = actionKeyLabels_[static_cast<size_t>(Action::Ultimate)].c_str();
    ult.cooldown = player_.ultCooldown;
    ult.cooldownMax = tuning_.abilities.ultimate.cooldown;
    ult.active = player_.ultTimer;
    ult.activeMax = tuning_.abilities.ultimate.duration;

    m.nox = run_.nox;
    m.pureNox = run_.pureNox;
    m.level = run_.level;
    m.xp = run_.xp;
    m.xpNext = xpToNextLevel(run_.level, tuning_.economy);
    if (levelToastTimer_ > 0.0f) {
        m.levelToast = levelToastLevel_;
        m.levelToastSub = levelToastSub_;
        m.levelToastAge = kLevelToastSeconds - levelToastTimer_;
        m.levelToastAlpha = std::clamp(std::min(m.levelToastAge / 0.25f, levelToastTimer_ / 0.8f), 0.0f, 1.0f);
    }
    m.skillTreeOpen = skillTreeOpen_;
    m.skillTreeKey = actionKeyLabels_[static_cast<size_t>(Action::SkillTree)].c_str();
    const SkillCallInfo call = skillCall(skillTree_, run_, skillSeen_);
    m.powerCall = call.call == SkillCall::PureReady  ? ui::PowerCall::PureReady
                  : call.call == SkillCall::PurePath ? ui::PowerCall::PurePath
                  : call.call == SkillCall::Nox      ? ui::PowerCall::Nox
                                                     : ui::PowerCall::None;
    m.skillsInReach = call.inReach;
    m.lull = screen_ == AppScreen::Playing &&
             std::none_of(enemies_.begin(), enemies_.end(), [](const Enemy& e) { return e.alive && e.aggroed; });
    if (const int every = tuning_.economy.pureNoxEveryLevels; every > 0) {
        m.nextPureLevel = (run_.level / every + 1) * every;
    }
    const float interval = currentFireInterval();
    m.fireSpread = interval > 0.0f ? std::clamp(player_.fireCooldown / interval, 0.0f, 1.0f) : 0.0f;
    m.hitMarker = std::clamp(hitMarker_, 0.0f, 1.0f);
    m.damageFlash = std::clamp(player_.damageFlash / 0.45f, 0.0f, 1.0f);
    m.slowed = (screen_ == AppScreen::Playing && footing_.inInk() > 0.4f) && curseRank(Curse::SinnersThirst) == 0;
    m.swift = hasSkill(SkillFlag::Momentum) ? std::clamp(player_.dashSpeedTimer / std::max(0.001f, tuning_.abilities.dash.speedBuffDuration), 0.0f, 1.0f) : 0.0f;
    m.fps = fps();
    m.wave = run_.wave + 1;
    m.waveCount = waveCount();
    m.testEnemy = testBoth_ ? "Both Unbound Wardens" : testEnemy_ ? archetype(*testEnemy_).name : nullptr;
    const int here = arenaMap_.places.empty() ? -1 : placeHere();
    if (!arenaMap_.places.empty()) { // where he is counts, not how many waves have come
        m.wave = 1 + 10 * (here + 1) + (here >= 0 ? encounter_.places[static_cast<size_t>(here)].wave : 0);
        m.place = here >= 0 && !inComb() ? encounter_.places[static_cast<size_t>(here)].title.c_str() : ""; // there what he has to do is worth more
        m.goal = journeyGoal();
    }
    m.enemiesAlive = here == encounter_.place ? encounter_.wave.remaining() + static_cast<int>(encounter_.arriving.size()) : 0;
    m.stirring = encounter_.phase == EncounterPhase::Stirring && encounter_.wave.sent == 0;
    m.wardens = testBoth_ || encounter_.phase == EncounterPhase::Wardens;
    m.arenaCleared = exitOpen();
    if (encounter_.bannerTimer > 0.0f && encounter_.banner != nullptr) {
        m.banner = encounter_.banner;
        m.bannerSub = encounter_.bannerSub;
        const float shown = encounter_.bannerDuration - encounter_.bannerTimer;
        m.bannerAlpha = std::clamp(std::min(shown / 0.4f, encounter_.bannerTimer / 0.8f), 0.0f, 1.0f);
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    for (size_t i = 0; i < enemies_.size(); ++i) {
        const Enemy& imp = enemies_[i];
        if (!imp.alive) {
            continue;
        }
        if (imp.type == EnemyType::Velmora) { // hers is the bar at the top
            m.boss = imp.queen.move != QueenMove::Sleep ? archetype(imp).name : nullptr;
            m.bossHp = imp.hp / std::max(imp.maxHp, 1.0f);
            m.bossEyes = imp.queen.eyes();
            m.enraged = imp.queen.raging;
            continue;
        }
        m.enemiesAlive += arenaMap_.places.empty() || imp.place == here ? 1 : 0;
        if (imp.type == EnemyType::Warden) {
            m.wardenHp[imp.warden.mirrored ? 1 : 0] = imp.hp / std::max(imp.maxHp, 1.0f);
            m.enraged = imp.warden.enraged;
        }
        if (imp.riseTimer > 0.0f || imp.held() || (imp.flies() && imp.hp >= imp.maxHp) || (imp.type == EnemyType::Nest && !imp.aggroed)) {
            continue; // no bar until it is all the way out, or once he has it by the throat
        }
        nu::Vec2 screen{};
        const float spread = imp.type == EnemyType::Sludge ? 0.65f * (1.0f - std::abs(imp.sludge.up.y)) : 0.0f; // on a wall its feet reach higher than its back
        if (!projectWorldToScreen(viewCamera_, imp.position + enemyAnim_.renderOffset(i) + nu::Vec3{0.0f, 2.0f * archetype(imp).halfHeight + 0.25f + spread, 0.0f},
                                  viewport->Size.x, viewport->Size.y, screen)) {
            continue;
        }
        ui::EnemyMarker marker;
        marker.screen = ImVec2{screen.x + viewport->Pos.x, screen.y + viewport->Pos.y};
        marker.hpPct = imp.maxHp > 0.0f ? imp.hp / imp.maxHp : 0.0f;
        marker.aggroed = imp.aggroed;
        marker.windingUp = imp.windingUp;
        marker.finishable = finisherWeak(imp, tuning_.finisher);
        marker.prompted = static_cast<int>(i) == player_.finisherPrompt && screen_ == AppScreen::Playing;
        m.enemies.push_back(marker);
        if (marker.prompted) {
            const nu::InputBinding& key = settings_.controls[Action::Finisher];
            m.finisher = {static_cast<int>(i), marker.screen,
                          actionKeyLabels_[static_cast<size_t>(Action::Finisher)].c_str(),
                          key == nu::InputBinding::mouse(nu::MouseButton::Right)};
        }
    }
    if (settings_.showDamageNumbers) {
        for (const DamageNumber& dn : damageNumbers_) {
            nu::Vec2 screen{};
            if (!projectWorldToScreen(viewCamera_, dn.worldPos, viewport->Size.x, viewport->Size.y, screen)) {
                continue;
            }
            ui::DamagePopup popup;
            popup.screen = ImVec2{screen.x + viewport->Pos.x, screen.y + viewport->Pos.y};
            popup.amount = dn.amount;
            popup.age = dn.age;
            popup.lifetime = dn.lifetime;
            popup.heal = dn.heal;
            m.popups.push_back(popup);
        }
    }
    return m;
}

void GameApp::drawGameplayHud() {
    if (!devView_.empty()) {
        return;
    }
    const float step = ImGui::GetIO().DeltaTime / 0.35f;
    hudShown_ = std::clamp(hudShown_ + (screen_ == AppScreen::Cutscene || screen_ == AppScreen::Death ? -step : step), 0.0f, 1.0f);
    if (hudShown_ <= 0.0f) {
        return;
    }
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const int first = dl->VtxBuffer.Size;
    hud_.draw(buildHudModel(), gui());
    drawTollPrompt();
    drawCurseHud();
    ui::fadeVertices(dl, first, hudShown_);
    drawSkillTreePanel();
}

void GameApp::updateMenuCamera(float dt) {
    const bool menuBackdrop =
        screen_ == AppScreen::MainMenu || (screen_ == AppScreen::Settings && settingsReturn_ == AppScreen::MainMenu);
    if (!menuBackdrop) {
        return;
    }
    // Slow orbit around the arena centre as a living backdrop.
    const float angle = menuTime_ * 0.06f + 0.9f;
    const nu::Vec3 focus{0.0f, 1.0f, 1.0f};
    const float deep = std::sin(angle); // the orbit is flatter on the gate's side, to stay inside its wall
    const nu::Vec3 eye{focus.x + std::cos(angle) * 36.0f, 15.0f, focus.z + deep * (30.0f + 6.0f * deep)};
    const nu::Vec3 dir = glm::normalize(focus - eye);
    camera().setMode(nu::CameraMode::Free);
    camera().setPosition(eye);
    camera().yaw = glm::degrees(std::atan2(dir.z, dir.x));
    camera().pitch = glm::degrees(std::asin(dir.y));
    camera().update();
    (void)dt;
}

void GameApp::updateScreenTransition() {
    if (screen_ == lastScreen_) {
        return;
    }
    const auto isMenuLike = [](AppScreen sc) { return sc == AppScreen::MainMenu || sc == AppScreen::MapEditor; };
    // Fade on scene changes (menu <-> play/editor, death -> retry); overlays like pause/settings pop in instantly.
    if (isMenuLike(screen_) || isMenuLike(lastScreen_) ||
        (lastScreen_ == AppScreen::Death && screen_ == AppScreen::Playing)) {
        if (!(lastScreen_ == AppScreen::MainMenu && screen_ == AppScreen::Settings) &&
            !(lastScreen_ == AppScreen::Settings && screen_ == AppScreen::MainMenu)) {
            screenFade_ = 1.0f;
        }
    }
    if (screen_ == AppScreen::Playing && lastScreen_ != AppScreen::Paused && lastScreen_ != AppScreen::Settings &&
        lastScreen_ != AppScreen::Cutscene) {
        hud_.reset();
    }
    screenTime_ = 0.0f;
    lastScreen_ = screen_;
}

} // namespace nine
