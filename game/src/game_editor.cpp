// Map editor: entering / leaving, picking and dragging objects and terrain pieces, its panel.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "game_math.hpp"
#include "arena_dressing.hpp"
#include "arena_greybox.hpp"
#include "procgen.hpp"
#include "props.hpp"
#include "ui/menus.hpp"
#include "ui/theme.hpp"
#include "nu/core/log.hpp"
#include "nu/core/paths.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <limits>
#include <optional>

namespace nine {
namespace {

constexpr float kSnapStep = 0.5f;
constexpr float kYawSnap = 15.0f;
constexpr float kRebuildInterval = 0.12f; ///< Live terrain preview while dragging / sliding.

[[nodiscard]] float snapTo(float v, float step) {
    return std::round(v / step) * step;
}

/// Footprint area of a terrain piece (smaller pieces win when several are under the cursor).
[[nodiscard]] float footprint(const MapObject& obj) {
    return obj.size.x * obj.size.z;
}

} // namespace

void GameApp::enterMapEditor() {
    leaveComb(); // it edits Arena I, and saves over its file
    closeSkillTree();
    saveArenaMap(arenaMapPath(), arenaMap_);
    screen_ = AppScreen::MapEditor;
    denChains_.hang();
    gameplayActive_ = true;
    freeCameraMode_ = true;
    camera().setMode(nu::CameraMode::Free);
    camera().setPosition(nu::Vec3{0.0f, 34.0f, 58.0f});
    camera().yaw = -90.0f;
    camera().pitch = -38.0f;
    camera().update();
    input().setRelativeMouse(false);
    editorSelection_ = -3;
    editorDragging_ = false;
    editorTerrainDirty_ = false;
    editorNavDirty_ = false;
    restoreProps();
    if (editorShowNav_) {
        rebuildNavOverlay();
    }
}

void GameApp::leaveMapEditor(bool save) {
    builtMap_ = {}; // edited, saved or not
    if (save) {
        saveArenaMap(arenaMapPath(), arenaMap_);
    }
    rebuildWorld();
    restartWorldLoops(); // braziers / ink pools may have moved
    freeCameraMode_ = false;
    camera().setMode(nu::CameraMode::ThirdPerson);
    enterMainMenu();
}

void GameApp::screenRay(float screenX, float screenY, nu::Vec3& origin, nu::Vec3& dir) {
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
    origin = unproject(-1.0f);
    const nu::Vec3 farPt = unproject(1.0f);
    dir = glm::length(farPt - origin) > 1.0e-5f ? glm::normalize(farPt - origin) : nu::Vec3{0.0f, -1.0f, 0.0f};
}

void GameApp::rebuildNavOverlay() {
    // Walkable cells, tinted by height (low blue, ground green, high amber); walls of a wall
    // foot or a prop are left out, so the gaps show where enemies cannot go.
    if (navOverlayMesh_.indexCount > 0) {
        renderer().meshes().destroy(navOverlayMesh_);
    }
    navOverlayMesh_ = {};
    if (!nav_.valid()) {
        return;
    }
    MeshBuilder mb;
    const float half = nav_.cellSize * 0.42f;
    for (int z = 0; z < nav_.depth; ++z) {
        for (int x = 0; x < nav_.width; ++x) {
            if (!nav_.walkableCell(x, z)) {
                continue;
            }
            const nu::Vec2 c = nav_.cellCenter(x, z);
            const float h = nav_.cellHeight(x, z);
            const float y = h + 0.08f;
            const nu::Vec3 low{0.15f, 0.35f, 1.0f};
            const nu::Vec3 mid{0.2f, 0.9f, 0.3f};
            const nu::Vec3 high{1.0f, 0.7f, 0.1f};
            const nu::Vec3 color = h < 0.0f ? glm::mix(mid, low, std::clamp(-h / 1.5f, 0.0f, 1.0f))
                                            : glm::mix(mid, high, std::clamp(h / 3.0f, 0.0f, 1.0f));
            mb.quad({c.x - half, y, c.y + half}, {c.x + half, y, c.y + half}, {c.x + half, y, c.y - half},
                    {c.x - half, y, c.y - half}, color);
        }
    }
    if (!mb.empty()) {
        navOverlayMesh_ = renderer().meshes().create(mb.verts, mb.indices);
    }
}

void GameApp::updateMapEditor(float dt) {
    // Live preview of terrain edits, at most every kRebuildInterval.
    editorRebuildTimer_ = std::max(0.0f, editorRebuildTimer_ - dt);
    if (editorTerrainDirty_ && editorRebuildTimer_ <= 0.0f) {
        rebuildTerrainVisuals();
        editorTerrainDirty_ = false;
        editorRebuildTimer_ = kRebuildInterval;
        editorNavDirty_ = true;
    }

    // Wait for the final position, including releases over the panel and slider edits.
    if (editorNavDirty_ && !editorTerrainDirty_ && !input().mouseDown(nu::MouseButton::Left)) {
        rebuildMapCollisions();
        bakeNavGrid();
        if (editorShowNav_) {
            rebuildNavOverlay();
        }
        editorNavDirty_ = false;
    }

    if (ImGui::GetIO().WantCaptureMouse) {
        editorDragging_ = false;
        return;
    }

    const nu::Vec2 mouse = input().mousePosition();
    nu::Vec3 rayOrigin{};
    nu::Vec3 rayDir{};
    screenRay(mouse.x, mouse.y, rayOrigin, rayDir);

    if (input().consumeBindingPressed(nu::InputBinding::mouse(nu::MouseButton::Left))) {
        const auto hit = terrain_.raycast(rayOrigin, rayDir, 600.0f);
        if (hit) {
            const nu::Vec3 ground = *hit;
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
                const MapObject& obj = arenaMap_.objects[static_cast<size_t>(i)];
                if (isTerrainKind(obj.kind)) {
                    continue;
                }
                const float d = flatDistance(ground, obj.position);
                if (d < best && std::abs(ground.y - obj.position.y) < 2.5f) {
                    best = d;
                    bestSel = i;
                }
            }
            if (bestSel == -3) { // nothing small nearby: the smallest terrain piece under the cursor
                float bestArea = std::numeric_limits<float>::max();
                for (int i = 0; i < static_cast<int>(arenaMap_.objects.size()); ++i) {
                    const MapObject& obj = arenaMap_.objects[static_cast<size_t>(i)];
                    if (isTerrainKind(obj.kind) && terrainPieceFrom(obj).contains({ground.x, ground.z}, 0.3f) &&
                        footprint(obj) < bestArea) {
                        bestArea = footprint(obj);
                        bestSel = i;
                    }
                }
            }
            editorSelection_ = bestSel;
            editorDragging_ = bestSel != -3;
            if (editorDragging_) {
                const nu::Vec3 at = bestSel == -2   ? arenaMap_.spawnPoint
                                    : bestSel == -1 ? arenaMap_.nextLevelPoint
                                                    : arenaMap_.objects[static_cast<size_t>(bestSel)].position;
                editorDragOffset_ = {at.x - ground.x, at.z - ground.z};
                editorDragPlaneY_ = ground.y;
            }
        } else {
            editorSelection_ = -3;
        }
    }

    if (!input().mouseDown(nu::MouseButton::Left)) {
        if (editorDragging_ && editorSelection_ >= 0 &&
            isTerrainKind(arenaMap_.objects[static_cast<size_t>(editorSelection_)].kind)) {
            editorTerrainDirty_ = true; // final rebuild (and nav) on release
            editorRebuildTimer_ = 0.0f;
        }
        editorDragging_ = false;
    }

    if (editorDragging_ && std::abs(rayDir.y) > 1.0e-4f) {
        // The grab point slides on a level plane through where it was picked up.
        const float t = (editorDragPlaneY_ - rayOrigin.y) / rayDir.y;
        if (t > 0.0f) {
            const nu::Vec3 onPlane = rayOrigin + rayDir * t;
            nu::Vec2 xz{onPlane.x + editorDragOffset_.x, onPlane.z + editorDragOffset_.y};
            if (editorSnap_) {
                xz = {snapTo(xz.x, kSnapStep), snapTo(xz.y, kSnapStep)};
            }
            if (editorSelection_ == -2) {
                arenaMap_.spawnPoint = {xz.x, 2.0f, xz.y};
                editorTerrainDirty_ = true; // the landing slab follows the spawn
            } else if (editorSelection_ == -1) {
                arenaMap_.nextLevelPoint = {xz.x, 0.05f, xz.y};
            } else if (editorSelection_ >= 0 && editorSelection_ < static_cast<int>(arenaMap_.objects.size())) {
                MapObject& obj = arenaMap_.objects[static_cast<size_t>(editorSelection_)];
                if (obj.position.x != xz.x || obj.position.z != xz.y) {
                    obj.position.x = xz.x;
                    obj.position.z = xz.y;
                    if (isTerrainKind(obj.kind)) {
                        editorTerrainDirty_ = true;
                    } else {
                        obj.position.y = terrain_.surfaceHeight(obj.position);
                        editorNavDirty_ |= isPropKind(obj.kind) || obj.kind == MapObjectKind::InkPool;
                    }
                }
            }
        }
    }
}

void GameApp::drawEditorTerrainHighlight(nu::RenderScene& scene) {
    if (editorSelection_ < 0 || editorSelection_ >= static_cast<int>(arenaMap_.objects.size())) {
        return;
    }
    const MapObject& obj = arenaMap_.objects[static_cast<size_t>(editorSelection_)];
    if (!isTerrainKind(obj.kind)) {
        return;
    }
    // A faint gold volume around the selected piece (it follows a drag before the rebuild).
    const TerrainPiece piece = terrainPieceFrom(obj);
    const float bottom = obj.kind == MapObjectKind::Basin ? -piece.size.y : piece.base;
    const float top = obj.kind == MapObjectKind::Basin ? 0.1f : piece.highTop();
    nu::DrawItem box;
    box.mesh = &cubeMesh_;
    box.transform = procgen::trs({piece.center.x, (bottom + top) * 0.5f, piece.center.y}, piece.yaw,
                                 {piece.size.x + 0.2f, top - bottom + 0.2f, piece.size.z + 0.2f});
    const float pulse = 0.75f + 0.25f * std::sin(static_cast<float>(ImGui::GetTime()) * 4.0f);
    box.material.baseColor = {0.9f, 0.7f, 0.25f, 0.18f * pulse};
    box.material.emissive = {0.9f * pulse, 0.6f * pulse, 0.15f * pulse, 1.0f};
    box.blend = nu::BlendMode::Additive;
    box.castShadow = false;
    scene.draws.push_back(box);
}

void GameApp::drawMapEditorUi() {
    const float s = gui();
    ImGui::SetNextWindowPos(ImVec2{16.0f * s, 16.0f * s}, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2{380.0f * s, 860.0f * s}, ImGuiCond_Always);
    ImGui::Begin("##MapEditor", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(ui::fonts().heading, 17.0f);
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::col::kBronze), "MAP EDITOR");
    ImGui::PopFont();
    ImGui::TextDisabled("WASD/QE move - RMB look - LMB drag");
    ImGui::Checkbox("Snap to 0.5 m / 15 deg", &editorSnap_);
    if (ImGui::Checkbox("Show where enemies can walk", &editorShowNav_) && editorShowNav_) {
        rebuildNavOverlay();
    }
    ImGui::Separator();

    struct AddEntry {
        const char* label;
        MapObjectKind kind;
    };
    constexpr AddEntry kAdd[] = {
        {"Imp", MapObjectKind::Imp},         {"Ink Pool", MapObjectKind::InkPool}, {"Ruin", MapObjectKind::Ruin},
        {"Pillar", MapObjectKind::Pillar},   {"Arch", MapObjectKind::Arch},        {"Brazier", MapObjectKind::Brazier},
        {"Bones", MapObjectKind::Bones},     {"Urn", MapObjectKind::Urn},          {"Cage", MapObjectKind::Cage},
        {"Terrace", MapObjectKind::Terrace}, {"Ramp", MapObjectKind::Ramp},        {"Stairs", MapObjectKind::Stairs},
        {"Basin", MapObjectKind::Basin},     {"Hellhound", MapObjectKind::Hellhound}, {"Husk", MapObjectKind::Husk},
        {"Tally slab", MapObjectKind::Tally}, {"Brute", MapObjectKind::Brute},     {"Rampart", MapObjectKind::Rampart},
        {"Statue", MapObjectKind::Statue},   {"Coffin", MapObjectKind::Coffin},    {"Cart", MapObjectKind::Cart},
        {"Lantern", MapObjectKind::Lantern}, {"Ribs", MapObjectKind::Ribs},        {"Scales", MapObjectKind::Scales},
        {"Crevice", MapObjectKind::Crevice},
    };
    ImGui::TextDisabled("Add at the centre of the view");
    const float cellW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2.0f) / 3.0f;
    for (size_t i = 0; i < std::size(kAdd); ++i) {
        if (i % 3 != 0) {
            ImGui::SameLine();
        }
        if (ImGui::Button(kAdd[i].label, ImVec2{cellW, 0.0f})) {
            MapObject obj{};
            obj.kind = kAdd[i].kind;
            const ImGuiViewport* vp = ImGui::GetMainViewport();
            nu::Vec3 origin{};
            nu::Vec3 dir{};
            screenRay(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f, origin, dir);
            const auto hit = terrain_.raycast(origin, dir, 600.0f);
            obj.position = hit ? *hit : camera().position();
            if (editorSnap_) {
                obj.position.x = snapTo(obj.position.x, kSnapStep);
                obj.position.z = snapTo(obj.position.z, kSnapStep);
            }
            obj.aggroRadius = 16.0f;
            obj.radius = obj.kind == MapObjectKind::InkPool ? 1.5f : 1.0f;
            switch (obj.kind) {
            case MapObjectKind::Terrace:
                obj.size = {8.0f, 2.4f, 8.0f};
                break;
            case MapObjectKind::Ramp:
                obj.size = {3.0f, 2.4f, 7.0f};
                break;
            case MapObjectKind::Stairs:
                obj.size = {3.5f, 2.4f, 5.0f};
                break;
            case MapObjectKind::Basin:
                obj.size = {12.0f, 1.6f, 9.0f};
                break;
            default:
                break;
            }
            if (isTerrainKind(obj.kind)) {
                obj.position.y = obj.kind == MapObjectKind::Basin ? 0.0f : terrain_.groundHeight({obj.position.x, obj.position.z});
                editorTerrainDirty_ = true;
            } else {
                obj.position.y = terrain_.surfaceHeight(obj.position);
            }
            arenaMap_.objects.push_back(obj);
            editorNavDirty_ = true;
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
        ImGui::Text("Selected: %s  (%.1f, %.1f, %.1f)", mapObjectKindName(obj.kind), obj.position.x, obj.position.y,
                    obj.position.z);
        if (isEnemyKind(obj.kind)) {
            ImGui::SliderFloat("Aggro radius", &obj.aggroRadius, 4.0f, 40.0f, "%.1f");
        }
        if (obj.kind == MapObjectKind::InkPool) {
            editorNavDirty_ |= ImGui::SliderFloat("Pool radius", &obj.radius, 0.8f, 4.0f, "%.1f");
        }
        if (isPropKind(obj.kind)) {
            editorNavDirty_ |= ImGui::SliderFloat("Yaw", &obj.yaw, -180.0f, 180.0f, "%.0f deg");
            editorNavDirty_ |= ImGui::SliderFloat("Scale", &obj.scale, 0.5f, 2.0f, "%.2f");
            editorNavDirty_ |= ImGui::SliderInt("Variant", &obj.variant, 0, obj.kind == MapObjectKind::Pillar ? 4 : 2);
        }
        if (isTerrainKind(obj.kind)) {
            bool changed = false;
            const char* heightLabel = obj.kind == MapObjectKind::Terrace ? "Height"
                                      : obj.kind == MapObjectKind::Basin ? "Depth"
                                                                         : "Rise";
            changed |= ImGui::SliderFloat("Width", &obj.size.x, 1.0f, 30.0f, "%.1f m");
            changed |= ImGui::SliderFloat(obj.kind == MapObjectKind::Ramp || obj.kind == MapObjectKind::Stairs ? "Run" : "Length",
                                          &obj.size.z, 1.0f, 30.0f, "%.1f m");
            changed |= ImGui::SliderFloat(heightLabel, &obj.size.y, 0.3f, obj.kind == MapObjectKind::Basin ? 4.0f : 8.0f, "%.2f m");
            if (obj.kind != MapObjectKind::Basin) {
                changed |= ImGui::SliderFloat("Stands at", &obj.position.y, -4.0f, 8.0f, "%.2f m");
                if (ImGui::Button("Stand on the ground under it", ImVec2{-1.0f, 0.0f})) {
                    obj.position.y = terrain_.groundHeight({obj.position.x, obj.position.z});
                    changed = true;
                }
            }
            if (ImGui::SliderFloat("Yaw", &obj.yaw, -180.0f, 180.0f, "%.0f deg")) {
                if (editorSnap_) {
                    obj.yaw = snapTo(obj.yaw, kYawSnap);
                }
                changed = true;
            }
            changed |= ImGui::SliderInt("Variant (0 dressed, 1 broken)", &obj.variant, 0, 1);
            if (editorSnap_ && changed) {
                obj.size.x = snapTo(obj.size.x, kSnapStep);
                obj.size.z = snapTo(obj.size.z, kSnapStep);
                obj.size.y = snapTo(obj.size.y, 0.1f);
                obj.position.y = snapTo(obj.position.y, 0.1f);
            }
            if (changed) {
                editorTerrainDirty_ = true;
            }
            if (obj.kind == MapObjectKind::Ramp || obj.kind == MapObjectKind::Stairs) {
                const float slope = glm::degrees(std::atan2(obj.size.y, obj.size.z));
                ImGui::TextDisabled("Rises toward local +Z; slope %.0f deg%s", slope, slope > 45.0f ? " (too steep to walk)" : "");
            }
        }
        if (ImGui::Button("Delete selected", ImVec2{-1.0f, 0.0f})) {
            if (isTerrainKind(obj.kind)) {
                editorTerrainDirty_ = true;
            }
            editorNavDirty_ = true;
            arenaMap_.objects.erase(arenaMap_.objects.begin() + editorSelection_);
            editorSelection_ = -3;
        }
    } else {
        ImGui::TextDisabled("Nothing selected");
    }

    ImGui::Dummy(ImVec2{0.0f, 8.0f * s});
    // In a level of places, each has its own: those of the place looked at.
    std::vector<WaveSpec>* waves = &arenaMap_.waves;
    if (!arenaMap_.places.empty()) {
        const auto look = terrain_.raycast(camera().position(), camera().forward(), 600.0f);
        const int place = placeAt(arenaMap_, look ? *look : camera().position());
        waves = place >= 0 ? &arenaMap_.places[static_cast<size_t>(place)].waves : nullptr;
        ImGui::TextUnformatted(place >= 0 ? arenaMap_.places[static_cast<size_t>(place)].name.c_str() : "Look at a place to edit its waves");
    }
    ImGui::TextDisabled("Ink waves (after the placed enemies)");
    for (size_t i = 0; waves != nullptr && i < waves->size(); ++i) {
        WaveSpec& wave = (*waves)[i];
        char label[32];
        std::snprintf(label, sizeof(label), "Wave %zu Imps", i + 2);
        ImGui::SliderInt(label, &wave.imps, 0, 8);
        std::snprintf(label, sizeof(label), "Wave %zu Hellhounds", i + 2);
        ImGui::SliderInt(label, &wave.hellhounds, 0, 6);
        std::snprintf(label, sizeof(label), "Wave %zu Brutes", i + 2);
        ImGui::SliderInt(label, &wave.brutes, 0, 3);
        if (wave.total() == 0) {
            wave.imps = 1; // a wave needs someone in it
        }
    }
    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button("+ Wave", ImVec2{half, 0.0f}) && waves != nullptr && waves->size() < 6) {
        waves->push_back({3, 0});
    }
    ImGui::SameLine();
    if (ImGui::Button("- Wave", ImVec2{half, 0.0f}) && waves != nullptr && !waves->empty()) {
        waves->pop_back();
    }

    ImGui::Dummy(ImVec2{0.0f, 12.0f * s});
    if (ImGui::Button("Save", ImVec2{-1.0f, 0.0f})) {
        (void)saveArenaMap(arenaMapPath(), arenaMap_);
    }
    if (ImGui::Button("Back to Menu", ImVec2{-1.0f, 0.0f})) {
        leaveMapEditor(true);
    }
    ImGui::End();
}

} // namespace nine
