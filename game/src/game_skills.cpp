// Skill tree: open / close, unlocking nodes, the panel.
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

void GameApp::toggleSkillTree() {
    if (screen_ != AppScreen::Playing) {
        return;
    }
    skillTreeOpen_ = !skillTreeOpen_;
    if (skillTreeOpen_) {
        gameplayActive_ = false;
        input().setRelativeMouse(false);
    } else {
        gameplayActive_ = true;
        input().setRelativeMouse(true);
    }
}

void GameApp::closeSkillTree() {
    if (!skillTreeOpen_) {
        return;
    }
    skillTreeOpen_ = false;
    if (screen_ == AppScreen::Playing) {
        gameplayActive_ = true;
        input().setRelativeMouse(true);
    }
}

void GameApp::tryUnlockSkill(int nodeId) {
    switch (nodeId) {
    case 1:
        if (!run_.skills.minorDashSteer && run_.nox >= tuning_.economy.minorSkillCost) {
            run_.nox -= tuning_.economy.minorSkillCost;
            run_.skills.minorDashSteer = true;
            sounds_.play(Sfx::SkillUnlock);
        }
        break;
    case 2:
        if (!run_.skills.minorBarrierReload && run_.nox >= tuning_.economy.minorSkillCost) {
            run_.nox -= tuning_.economy.minorSkillCost;
            run_.skills.minorBarrierReload = true;
            sounds_.play(Sfx::SkillUnlock);
        }
        break;
    case 3:
        if (run_.skills.minorDashSteer && !run_.skills.majorDashSpeed && run_.pureNox >= tuning_.economy.majorSkillCost) {
            run_.pureNox -= tuning_.economy.majorSkillCost;
            run_.skills.majorDashSpeed = true;
            sounds_.play(Sfx::SkillUnlock);
        }
        break;
    case 4:
        if (run_.skills.minorBarrierReload && !run_.skills.majorBarrierNova && run_.pureNox >= tuning_.economy.majorSkillCost) {
            run_.pureNox -= tuning_.economy.majorSkillCost;
            run_.skills.majorBarrierNova = true;
            sounds_.play(Sfx::SkillUnlock);
        }
        break;
    default:
        break;
    }
}

void GameApp::drawSkillTreePanel() {
    if (!skillTreeOpen_) {
        return;
    }
    const float s = gui();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    const ImVec2 vpMax{viewport->WorkPos.x + viewport->WorkSize.x, viewport->WorkPos.y + viewport->WorkSize.y};
    bg->AddRectFilled(viewport->WorkPos, vpMax, IM_COL32(4, 3, 4, 150));

    const ImVec2 size{620.0f * s, 540.0f * s};
    const ImVec2 min{viewport->WorkPos.x + (viewport->WorkSize.x - size.x) * 0.5f,
                     viewport->WorkPos.y + (viewport->WorkSize.y - size.y) * 0.5f};
    const ImVec2 max{min.x + size.x, min.y + size.y};
    ImGui::SetNextWindowPos(min, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    ImGui::Begin("##SkillTree", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ui::framedPanel(dl, min, max, s);
    const float cx = min.x + size.x * 0.5f;
    ui::textCentered(dl, ui::fonts().heading, 28.0f * s, cx, min.y + 22.0f * s, ui::col::kBone, "SKILL TREE", 1.5f);
    char wallet[64];
    std::snprintf(wallet, sizeof(wallet), "%d NOX    %d PURE NOX", run_.nox, run_.pureNox);
    ui::textCentered(dl, ui::fonts().semibold, 14.0f * s, cx, min.y + 62.0f * s, ui::col::kBoneDim, wallet);
    ui::ornamentRule(dl, ImVec2{cx, min.y + 88.0f * s}, size.x * 0.55f, ui::col::kBronze, s);

    const float top = min.y + 110.0f * s;
    const float h = size.y - 110.0f * s - 80.0f * s;
    const float w = size.x;
    const ImVec2 start{min.x + w * 0.5f, top + h * 0.86f};
    const ImVec2 minor1{min.x + w * 0.28f, top + h * 0.52f};
    const ImVec2 minor2{min.x + w * 0.72f, top + h * 0.52f};
    const ImVec2 major1{min.x + w * 0.28f, top + h * 0.16f};
    const ImVec2 major2{min.x + w * 0.72f, top + h * 0.16f};

    auto link = [&](ImVec2 a, ImVec2 b, bool unlocked) {
        if (unlocked) {
            dl->AddLine(a, b, ui::withAlpha(ui::col::kEmberDeep, 0.35f), 8.0f * s);
        }
        dl->AddLine(a, b, unlocked ? ui::col::kEmber : IM_COL32(70, 62, 58, 220), 2.5f * s);
    };
    link(start, minor1, run_.skills.minorDashSteer);
    link(start, minor2, run_.skills.minorBarrierReload);
    link(minor1, major1, run_.skills.majorDashSpeed);
    link(minor2, major2, run_.skills.majorBarrierNova);

    struct Node {
        ImVec2 pos;
        const char* title;
        const char* cost;
        bool pure;
        const char* desc;
        bool owned;
        bool available;
        int id;
    };
    const Node nodes[] = {
        {start, "ORIGIN", "", false, "", true, false, 0},
        {minor1, "DIRECTIONAL\nDASH", "2", false, "Dash starts the way you are moving, not the way you face.", run_.skills.minorDashSteer,
         !run_.skills.minorDashSteer && run_.nox >= tuning_.economy.minorSkillCost, 1},
        {minor2, "BARRIER\nRELOAD", "2", false, "When the barrier ends, your clip refills instantly.",
         run_.skills.minorBarrierReload, !run_.skills.minorBarrierReload && run_.nox >= tuning_.economy.minorSkillCost, 2},
        {major1, "DASH\nMOMENTUM", "5", true, "+50% move speed for 2s after dashing.", run_.skills.majorDashSpeed,
         run_.skills.minorDashSteer && !run_.skills.majorDashSpeed && run_.pureNox >= tuning_.economy.majorSkillCost, 3},
        {major2, "BARRIER\nNOVA", "5", true, "When the barrier ends it erupts: 50 damage and knockback nearby.",
         run_.skills.majorBarrierNova, run_.skills.minorBarrierReload && !run_.skills.majorBarrierNova && run_.pureNox >= tuning_.economy.majorSkillCost,
         4},
    };

    const float nodeR = 44.0f * s;
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const float t = static_cast<float>(ImGui::GetTime());
    for (const Node& n : nodes) {
        const float dx = mouse.x - n.pos.x;
        const float dy = mouse.y - n.pos.y;
        const bool hovered = dx * dx + dy * dy <= nodeR * nodeR;

        ImU32 fill = IM_COL32(18, 14, 14, 245);
        ImU32 border = IM_COL32(84, 74, 68, 230);
        ImU32 label = ui::col::kBoneDim;
        if (n.owned) {
            dl->AddCircleFilled(n.pos, nodeR * 1.35f, ui::withAlpha(ui::col::kEmberDeep, 0.18f), 40);
            fill = IM_COL32(70, 30, 14, 250);
            border = ui::col::kEmber;
            label = ui::col::kBone;
        } else if (n.available) {
            const float p = 0.5f + 0.5f * std::sin(t * 4.0f);
            fill = IM_COL32(40, 28, 20, 250);
            border = ui::lerpColor(ui::col::kBronze, ui::col::kGold, p);
            label = ui::col::kBone;
        }
        if (hovered && n.id > 0) {
            border = ui::lerpColor(border, IM_COL32(255, 255, 255, 255), 0.3f);
        }
        dl->AddCircleFilled(n.pos, nodeR, fill, 40);
        dl->AddCircle(n.pos, nodeR, border, 40, 2.0f * s);
        dl->AddCircle(n.pos, nodeR - 5.0f * s, ui::withAlpha(border, 0.35f), 40, 1.0f);

        // Multi-line title.
        char lineBuf[64];
        const char* p = n.title;
        const float lineSize = 13.0f * s;
        int lines = 1;
        for (const char* q = n.title; *q; ++q) {
            lines += *q == '\n' ? 1 : 0;
        }
        float lineY = n.pos.y - (static_cast<float>(lines) * lineSize * 1.15f) * 0.5f - (n.cost[0] ? 6.0f * s : 0.0f);
        while (*p) {
            int li = 0;
            while (*p && *p != '\n' && li < 63) {
                lineBuf[li++] = *p++;
            }
            lineBuf[li] = '\0';
            if (*p == '\n') {
                ++p;
            }
            ui::textCentered(dl, ui::fonts().heading, lineSize, n.pos.x, lineY, label, lineBuf);
            lineY += lineSize * 1.15f;
        }
        if (n.cost[0] != '\0' && !n.owned) {
            const ImU32 gem = n.pure ? ui::col::kGold : ui::col::kInk;
            const ImVec2 cs = ui::textSize(ui::fonts().semibold, 12.0f * s, n.cost);
            const float y = n.pos.y + 14.0f * s;
            ui::diamond(dl, ImVec2{n.pos.x - cs.x * 0.5f - 5.0f * s, y + cs.y * 0.5f}, 4.5f * s, gem);
            ui::text(dl, ui::fonts().semibold, 12.0f * s, ImVec2{n.pos.x - cs.x * 0.5f + 3.0f * s, y}, ui::col::kBone,
                     n.cost);
        }

        if (hovered && n.desc[0] != '\0') {
            ImGui::BeginTooltip();
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 18.0f);
            ImGui::TextUnformatted(n.desc);
            if (!n.owned) {
                ImGui::TextDisabled("%s %s", n.cost, n.pure ? "Pure Nox" : "Nox");
            }
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
        if (n.id > 0 && n.available && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            tryUnlockSkill(n.id);
        }
    }

    ImGui::SetCursorScreenPos(ImVec2{cx - 120.0f * s, max.y - 66.0f * s});
    if (ui::menuButton("CLOSE", 20.0f * s, 240.0f * s, s, false)) {
        closeSkillTree();
    }
    ImGui::End();
}

} // namespace nine
