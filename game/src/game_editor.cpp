// Map editor: entering / leaving, picking and dragging objects, its panel.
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

void GameApp::enterMapEditor() {
    closeSkillTree();
    saveArenaMap(arenaMapPath(), arenaMap_);
    screen_ = AppScreen::MapEditor;
    gameplayActive_ = true;
    freeCameraMode_ = true;
    camera().setMode(nu::CameraMode::Free);
    camera().setPosition(nu::Vec3{0.0f, 18.0f, 28.0f});
    camera().yaw = -90.0f;
    camera().pitch = -35.0f;
    camera().update();
    input().setRelativeMouse(false);
    editorSelection_ = -3;
    editorDragging_ = false;
}

void GameApp::leaveMapEditor(bool save) {
    if (save) {
        saveArenaMap(arenaMapPath(), arenaMap_);
    }
    rebuildMapCollisions();
    restartWorldLoops(); // braziers / ink pools may have moved
    freeCameraMode_ = false;
    camera().setMode(nu::CameraMode::ThirdPerson);
    enterMainMenu();
}

bool GameApp::screenToGround(float screenX, float screenY, nu::Vec3& out) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float ndcX = ((screenX - viewport->Pos.x) / viewport->Size.x) * 2.0f - 1.0f;
    const float ndcY = 1.0f - ((screenY - viewport->Pos.y) / viewport->Size.y) * 2.0f;
    const nu::Mat4 inv = glm::inverse(camera().viewProjection());
    auto unproject = [&](float z) {
        nu::Vec4 clip{ndcX, ndcY, z, 1.0f};
        nu::Vec4 world = inv * clip;
        if (std::abs(world.w) < 1.0e-5f) {
            return nu::Vec3{0.0f};
        }
        world /= world.w;
        return nu::Vec3{world.x, world.y, world.z};
    };
    const nu::Vec3 nearPt = unproject(-1.0f);
    const nu::Vec3 farPt = unproject(1.0f);
    const nu::Vec3 dir = farPt - nearPt;
    if (std::abs(dir.y) < 1.0e-5f) {
        return false;
    }
    const float t = -nearPt.y / dir.y;
    if (t < 0.0f || t > 1.0f) {
        return false;
    }
    out = nearPt + dir * t;
    return true;
}

void GameApp::updateMapEditor(float dt) {
    (void)dt;
    if (ImGui::GetIO().WantCaptureMouse) {
        editorDragging_ = false;
        return;
    }

    const nu::Vec2 mouse = input().mousePosition();
    nu::Vec3 ground{};
    const bool hitGround = screenToGround(mouse.x, mouse.y, ground);

    if (input().mousePressed(nu::MouseButton::Left) && hitGround) {
        float best = 2.2f;
        int bestSel = -3;
        if (flatDistance(ground, arenaMap_.spawnPoint) < best) {
            best = flatDistance(ground, arenaMap_.spawnPoint);
            bestSel = -2;
        }
        if (flatDistance(ground, arenaMap_.nextLevelPoint) < best) {
            best = flatDistance(ground, arenaMap_.nextLevelPoint);
            bestSel = -1;
        }
        for (int i = 0; i < static_cast<int>(arenaMap_.objects.size()); ++i) {
            const float d = flatDistance(ground, arenaMap_.objects[static_cast<size_t>(i)].position);
            if (d < best) {
                best = d;
                bestSel = i;
            }
        }
        editorSelection_ = bestSel;
        editorDragging_ = bestSel != -3;
    }

    if (!input().mouseDown(nu::MouseButton::Left)) {
        editorDragging_ = false;
    }

    if (editorDragging_ && hitGround) {
        ground.y = 0.0f;
        if (editorSelection_ == -2) {
            arenaMap_.spawnPoint = {ground.x, 2.0f, ground.z};
        } else if (editorSelection_ == -1) {
            arenaMap_.nextLevelPoint = {ground.x, 0.05f, ground.z};
        } else if (editorSelection_ >= 0 &&
                   editorSelection_ < static_cast<int>(arenaMap_.objects.size())) {
            MapObject& obj = arenaMap_.objects[static_cast<size_t>(editorSelection_)];
            if (obj.kind == MapObjectKind::InkPool) {
                ground.y = 0.05f;
            }
            obj.position = ground;
        }
    }

}

void GameApp::drawMapEditorUi() {
    const float s = gui();
    ImGui::SetNextWindowPos(ImVec2{16.0f * s, 16.0f * s}, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2{360.0f * s, 700.0f * s}, ImGuiCond_Always);
    ImGui::Begin("##MapEditor", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(ui::fonts().heading, 0.0f);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::col::kBronze), "MAP EDITOR");
    ImGui::PopFont();
    ImGui::TextDisabled("WASD/QE move - RMB look - LMB drag");
    ImGui::Separator();

    struct AddEntry {
        const char* label;
        MapObjectKind kind;
    };
    constexpr AddEntry kAdd[] = {
        {"Imp", MapObjectKind::Imp},       {"Ink Pool", MapObjectKind::InkPool}, {"Ruin", MapObjectKind::Ruin},
        {"Pillar", MapObjectKind::Pillar}, {"Arch", MapObjectKind::Arch},        {"Brazier", MapObjectKind::Brazier},
        {"Bones", MapObjectKind::Bones},   {"Urn", MapObjectKind::Urn},          {"Cage", MapObjectKind::Cage},
    };
    ImGui::TextDisabled("Add at camera");
    const float cellW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2.0f) / 3.0f;
    for (size_t i = 0; i < std::size(kAdd); ++i) {
        if (i % 3 != 0) {
            ImGui::SameLine();
        }
        if (ImGui::Button(kAdd[i].label, ImVec2{cellW, 0.0f})) {
            MapObject obj{};
            obj.kind = kAdd[i].kind;
            obj.position = camera().position();
            obj.position.y = obj.kind == MapObjectKind::InkPool ? 0.05f : 0.0f;
            obj.aggroRadius = 16.0f;
            obj.radius = obj.kind == MapObjectKind::InkPool ? 1.5f : 1.0f;
            arenaMap_.objects.push_back(obj);
            editorSelection_ = static_cast<int>(arenaMap_.objects.size()) - 1;
        }
    }

    ImGui::Dummy(ImVec2{0.0f, 8.0f * s});
    if (editorSelection_ == -2) {
        ImGui::TextUnformatted("Selected: Spawn (locked)");
    } else if (editorSelection_ == -1) {
        ImGui::TextUnformatted("Selected: Next Level (locked)");
    } else if (editorSelection_ >= 0 && editorSelection_ < static_cast<int>(arenaMap_.objects.size())) {
        MapObject& obj = arenaMap_.objects[static_cast<size_t>(editorSelection_)];
        ImGui::Text("Selected: %s", mapObjectKindName(obj.kind));
        if (obj.kind == MapObjectKind::Imp) {
            ImGui::SliderFloat("Aggro radius", &obj.aggroRadius, 4.0f, 40.0f, "%.1f");
        }
        if (obj.kind == MapObjectKind::InkPool) {
            ImGui::SliderFloat("Pool radius", &obj.radius, 0.8f, 4.0f, "%.1f");
        }
        if (isPropKind(obj.kind)) {
            ImGui::SliderFloat("Yaw", &obj.yaw, -180.0f, 180.0f, "%.0f deg");
            ImGui::SliderFloat("Scale", &obj.scale, 0.5f, 2.0f, "%.2f");
            ImGui::SliderInt("Variant", &obj.variant, 0, 2);
        }
        if (ImGui::Button("Delete selected", ImVec2{-1.0f, 0.0f})) {
            arenaMap_.objects.erase(arenaMap_.objects.begin() + editorSelection_);
            editorSelection_ = -3;
        }
    } else {
        ImGui::TextDisabled("Nothing selected");
    }

    ImGui::Dummy(ImVec2{0.0f, 8.0f * s});
    ImGui::TextDisabled("Ink waves (after the placed Imps)");
    for (size_t i = 0; i < arenaMap_.waves.size(); ++i) {
        char label[24];
        std::snprintf(label, sizeof(label), "Wave %zu Imps", i + 2);
        ImGui::SliderInt(label, &arenaMap_.waves[i], 1, 8);
    }
    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button("+ Wave", ImVec2{half, 0.0f}) && arenaMap_.waves.size() < 6) {
        arenaMap_.waves.push_back(3);
    }
    ImGui::SameLine();
    if (ImGui::Button("- Wave", ImVec2{half, 0.0f}) && !arenaMap_.waves.empty()) {
        arenaMap_.waves.pop_back();
    }

    ImGui::Dummy(ImVec2{0.0f, 12.0f * s});
    if (ImGui::Button("Save", ImVec2{-1.0f, 0.0f})) {
        saveArenaMap(arenaMapPath(), arenaMap_);
    }
    if (ImGui::Button("Back to Menu", ImVec2{-1.0f, 0.0f})) {
        leaveMapEditor(true);
    }
    ImGui::End();
}

} // namespace nine
