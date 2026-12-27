// The hub on Tab: the skill tree (PLAYTEST #17: open / close, buying nodes, the constellation view), and on its left what he
// carries, the passive and the curses (game_curse_screen.cpp). The tree's
// data and rules are in skill_tree.json / skill_tree.hpp.
#include "game_app.hpp"

#include "ui/menus.hpp"
#include "ui/theme.hpp"
#include "nu/core/log.hpp"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

namespace nine {
namespace {

constexpr float kZoomMin = 0.6f;
constexpr float kZoomMax = 1.8f;
constexpr float kTreeRadius = 7.8f; ///< Tree units the default view fits (nodes reach ~7).

ImU32 rgb(const std::array<int, 3>& c, float alpha = 1.0f) {
    return IM_COL32(c[0], c[1], c[2], static_cast<int>(255.0f * std::clamp(alpha, 0.0f, 1.0f)));
}

const char* branchLabel(const SkillTree& tree, const SkillNode& node) {
    const SkillBranch* b = tree.branch(node.branch);
    return b != nullptr && !b->name.empty() ? b->name.c_str() : "Bridge";
}

} // namespace

void GameApp::toggleSkillTree() {
    if (screen_ != AppScreen::Playing) {
        return;
    }
    if (skillTreeOpen_) {
        closeSkillTree();
        return;
    }
    skillTreeOpen_ = true;
    skillDragging_ = false;
    gameplayActive_ = false;
    input().setRelativeMouse(false);
}

void GameApp::closeSkillTree() {
    if (!skillTreeOpen_) {
        return;
    }
    skillTreeOpen_ = false;
    skillDragging_ = false;
    skillSeen_ = {run_.nox, run_.pureNox, skillCall(skillTree_, run_).call};
    if (screen_ == AppScreen::Playing) {
        gameplayActive_ = true;
        input().setRelativeMouse(true);
    }
}

void GameApp::tryUnlockSkill(int node) {
    const SkillUnlock result = unlockSkill(skillTree_, node, run_);
    if (result != SkillUnlock::Ok) {
        if (result != SkillUnlock::Owned && result != SkillUnlock::NotANode) {
            playUiBack(); // can't afford it, or nothing links to it yet
        }
        return;
    }
    const SkillNode& n = skillTree_.nodes[static_cast<size_t>(node)];
    refreshSkills(false);
    sounds_.play(Sfx::SkillUnlock);
    if (n.kind == SkillNodeKind::Major) {
        sounds_.play(Sfx::BarrierNova, 0.5f); // a heavier thud under the chime
    }
    skillBurstNode_ = node;
    skillBurstTime_ = 0.0f;
    NU_GAME_INFO("Skill bought: {} ({}, {}) - {} Nox, {} Pure Nox left", n.name,
                 n.kind == SkillNodeKind::Major ? "major" : "minor", branchLabel(skillTree_, n), run_.nox,
                 run_.pureNox);
}

float GameApp::drawPassiveCard(ImDrawList* dl, ImVec2 at, float width, float s, float time) {
    const SkillPassive& passive = skillTree_.passive;
    if (passive.name.empty()) {
        return at.y;
    }
    ImFont* body = ui::fonts().body;
    const float left = at.x + 74.0f * s;
    const float wrap = at.x + width - 16.0f * s - left;
    const float bodySize = 16.0f * s;
    const std::string desc = describeSkill(passive.desc, tuning_);
    const float descHeight = body->CalcTextSizeA(bodySize, 1.0e6f, wrap, desc.c_str()).y;
    const ImVec2 max{at.x + width, at.y + (passive.action == "finisher" ? 84.0f : 64.0f) * s + descHeight};
    ui::framedPanel(dl, at, max, s, ui::col::kEmber);

    // A mark of its own shape, always alight: nothing in the tree looks like it, because it is not for sale.
    const ImVec2 mark{at.x + 40.0f * s, at.y + 44.0f * s};
    const float beat = 0.5f + 0.5f * std::sin(time * 2.2f);
    ui::softBlot(dl, mark, (30.0f + 5.0f * beat) * s, 405, ui::withAlpha(ui::col::kEmberDeep, 0.4f), 5);
    ui::diamond(dl, mark, 22.0f * s, IM_COL32(30, 14, 9, 250));
    ui::diamond(dl, mark, 22.0f * s, ui::col::kEmber, false, 2.2f * s);
    ui::diamond(dl, mark, 16.0f * s, ui::withAlpha(ui::col::kGold, 0.55f), false, 1.2f * s);
    ui::roughDiamond(dl, mark, 9.0f * s, 406, ui::lerpColor(ui::col::kEmber, ui::col::kGold, beat));

    ui::text(dl, ui::fonts().heading, 11.0f * s, ImVec2{left, at.y + 13.0f * s}, ui::col::kEmber, "PASSIVE  \xC2\xB7  ALWAYS ACTIVE");
    ui::text(dl, ui::fonts().heading, 19.0f * s, ImVec2{left, at.y + 28.0f * s}, ui::col::kBone, passive.name.c_str());
    dl->AddText(body, bodySize, ImVec2{left, at.y + 54.0f * s}, ui::col::kBoneDim, desc.c_str(), nullptr, wrap);
    if (passive.action == "finisher") {
        const std::string key = "Press " + actionKeyLabels_[static_cast<size_t>(Action::Finisher)];
        ui::text(dl, ui::fonts().bold, 13.0f * s, ImVec2{left, at.y + 60.0f * s + descHeight}, ui::col::kGold, key.c_str());
    }
    return max.y;
}

void GameApp::drawSkillTreePanel() {
    if (!skillTreeOpen_) {
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    // Everything on it has to fit side by side, however small the window.
    const float s = std::min({gui(), viewport->WorkSize.y / 600.0f, viewport->WorkSize.x / 1060.0f});
    const ImVec2 vpMin = viewport->WorkPos;
    const ImVec2 vpMax{vpMin.x + viewport->WorkSize.x, vpMin.y + viewport->WorkSize.y};
    const float time = static_cast<float>(ImGui::GetTime());
    skillBurstTime_ += io.DeltaTime;

    ImGui::SetNextWindowPos(vpMin, ImGuiCond_Always);
    ImGui::SetNextWindowSize(viewport->WorkSize, ImGuiCond_Always);
    ImGui::Begin("##SkillTree", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // The night the tree hangs in: near black, a warm glow at the heart, slow ash rising.
    dl->AddRectFilled(vpMin, vpMax, IM_COL32(5, 4, 5, 232));
    // The default view fits the tree between the header (title, XP, wallet) and the footer help.
    const float fitTop = vpMin.y + 128.0f * s;
    const float fitBottom = vpMax.y - 44.0f * s;
    // On the left what he carries, in the rest the tree.
    const ImVec2 column{vpMin.x + 20.0f * s, vpMin.y + 20.0f * s};
    const float columnWidth = 312.0f * s;
    const float treeLeft = column.x + columnWidth;
    const float cx = 0.5f * (treeLeft + vpMax.x);
    const bool overColumn = io.MousePos.x < treeLeft;
    const ImVec2 center{cx + skillPan_.x, (fitTop + fitBottom) * 0.5f + skillPan_.y};
    const float unit = std::min(vpMax.x - treeLeft, fitBottom - fitTop) * 0.5f / kTreeRadius * skillZoom_;
    const float nodeScale = std::min(s, unit / skillZoom_ / 34.0f); // or they grow into each other
    ui::softBlot(dl, center, unit * 4.5f, 401, ui::withAlpha(ui::col::kEmberDeep, 0.10f), 6);
    for (int i = 0; i < 140; ++i) {
        const float fx = ui::hash01(i, 11);
        const float speed = 0.004f + 0.01f * ui::hash01(i, 12);
        const float fy = std::fmod(ui::hash01(i, 13) + 1.0f - time * speed, 1.0f);
        const float depth = 0.3f + 0.7f * ui::hash01(i, 14); // nearer motes follow the pan more
        const ImVec2 p{vpMin.x + std::fmod(fx * viewport->WorkSize.x + skillPan_.x * depth * 0.3f + 4.0f * viewport->WorkSize.x,
                                           viewport->WorkSize.x),
                       vpMin.y + fy * viewport->WorkSize.y + skillPan_.y * depth * 0.3f};
        const float flicker = 0.5f + 0.5f * std::sin(time * (1.0f + 2.0f * ui::hash01(i, 15)) + static_cast<float>(i));
        dl->AddCircleFilled(p, (0.8f + 1.4f * depth) * s,
                            ui::withAlpha(i % 5 == 0 ? ui::col::kEmber : ui::col::kAsh, (0.08f + 0.22f * flicker) * depth));
    }

    const auto toScreen = [&](nu::Vec2 p) { return ImVec2{center.x + p.x * unit, center.y - p.y * unit}; };
    const size_t count = skillTree_.nodes.size();
    std::vector<SkillUnlock> state(count, SkillUnlock::NotANode);
    std::vector<bool> owned(count, false);
    for (size_t i = 0; i < count; ++i) {
        owned[i] = static_cast<int>(i) == skillTree_.origin || ownsSkill(run_.skills, skillTree_.nodes[i].id);
        state[i] = checkSkillUnlock(skillTree_, static_cast<int>(i), run_);
    }
    const auto nodeColor = [&](const SkillNode& n) {
        const SkillBranch* b = skillTree_.branch(n.branch);
        return b != nullptr ? b->color : std::array<int, 3>{196, 146, 86};
    };
    const auto radiusOf = [&](const SkillNode& n) {
        // A dearer node is a bigger one.
        const float base = n.kind == SkillNodeKind::Origin  ? 30.0f
                           : n.kind == SkillNodeKind::Major ? 21.0f + 4.0f * static_cast<float>(n.cost)
                                                            : 10.0f + 2.0f * static_cast<float>(n.cost);
        return base * nodeScale * std::sqrt(skillZoom_);
    };

    // Hover (nearest node under the pointer).
    int hovered = skillForceHover_; // dev: --skillview (scripted tooltip screenshots)
    if (hovered < 0 && ImGui::IsWindowHovered() && !skillDragging_ && !overColumn) {
        float best = 1.0e9f;
        for (size_t i = 0; i < count; ++i) {
            const ImVec2 p = toScreen(skillTree_.nodes[i].pos);
            const float dx = io.MousePos.x - p.x;
            const float dy = io.MousePos.y - p.y;
            const float r = radiusOf(skillTree_.nodes[i]) + 4.0f * s;
            if (dx * dx + dy * dy <= r * r && dx * dx + dy * dy < best) {
                best = dx * dx + dy * dy;
                hovered = static_cast<int>(i);
            }
        }
    }
    if (hovered != skillHoverNode_ && hovered >= 0) {
        sounds_.play(Sfx::UiHover);
    }
    skillHoverNode_ = hovered;

    // Each branch's name stands beside its outermost node, on the side away from the middle.
    for (const SkillBranch& b : skillTree_.branches) {
        const SkillNode* tip = nullptr;
        for (const SkillNode& node : skillTree_.nodes) {
            if (node.branch == b.id && (tip == nullptr || glm::length(node.pos) > glm::length(tip->pos))) {
                tip = &node;
            }
        }
        if (b.name.empty() || tip == nullptr) {
            continue;
        }
        char upper[32];
        std::snprintf(upper, sizeof(upper), "%s", b.name.c_str());
        for (char* c = upper; *c != '\0'; ++c) {
            *c = static_cast<char>(std::toupper(static_cast<unsigned char>(*c)));
        }
        const float size = 22.0f * nodeScale * std::sqrt(skillZoom_);
        const ImVec2 dim = ui::textSize(ui::fonts().heading, size, upper);
        const ImVec2 p = toScreen(tip->pos);
        const float away = radiusOf(*tip) * 1.22f + 0.6f * size;
        const bool toLeft = tip->pos.x < -std::abs(tip->pos.y);
        ui::glowText(dl, ui::fonts().heading, size, ImVec2{toLeft ? p.x - away - dim.x : p.x + away, p.y - 0.5f * dim.y}, rgb(b.color, 0.85f), rgb(b.color, 0.18f),
                     5.0f * s, upper);
    }

    // Links: owned paths glow, the way forward is lit, the rest is cold.
    for (size_t i = 0; i < count; ++i) {
        for (const int j : skillTree_.nodes[i].neighbours) {
            if (j <= static_cast<int>(i)) {
                continue;
            }
            const ImVec2 a = toScreen(skillTree_.nodes[i].pos);
            const ImVec2 b = toScreen(skillTree_.nodes[static_cast<size_t>(j)].pos);
            const bool both = owned[i] && owned[static_cast<size_t>(j)];
            const bool open = owned[i] != owned[static_cast<size_t>(j)];
            const SkillNode& outer = owned[i] ? skillTree_.nodes[static_cast<size_t>(j)] : skillTree_.nodes[i];
            if (both) {
                dl->AddLine(a, b, ui::withAlpha(ui::col::kEmberDeep, 0.35f), 9.0f * s);
                dl->AddLine(a, b, ui::col::kEmber, 2.6f * s);
            } else if (open) {
                dl->AddLine(a, b, rgb(nodeColor(outer), 0.18f), 6.0f * s);
                dl->AddLine(a, b, rgb(nodeColor(outer), 0.55f), 1.6f * s);
            } else {
                dl->AddLine(a, b, IM_COL32(64, 56, 52, 170), 1.4f * s);
            }
        }
    }

    // Nodes.
    for (size_t i = 0; i < count; ++i) {
        const SkillNode& n = skillTree_.nodes[i];
        const ImVec2 p = toScreen(n.pos);
        const float r = radiusOf(n);
        const std::array<int, 3> c = nodeColor(n);
        const bool isHovered = static_cast<int>(i) == hovered;
        const bool buyable = state[i] == SkillUnlock::Ok;
        const bool reachable = buyable || state[i] == SkillUnlock::NoNox || state[i] == SkillUnlock::NoPureNox;
        const float beat = 0.5f + 0.5f * std::sin(time * (n.kind == SkillNodeKind::Major ? 5.0f : 3.5f));

        if (n.kind == SkillNodeKind::Origin) {
            ui::softBlot(dl, p, r * 2.2f, 402, ui::withAlpha(ui::col::kEmberDeep, 0.35f), 5);
            dl->AddCircleFilled(p, r, IM_COL32(26, 14, 10, 250), 48);
            dl->AddCircle(p, r, ui::col::kBronze, 48, 2.2f * s);
            dl->AddCircle(p, r * 0.72f, ui::withAlpha(ui::col::kBronze, 0.6f), 48, 1.2f * s);
            for (int k = 0; k < 8; ++k) {
                const float ang = static_cast<float>(k) * 0.785398f + time * 0.15f;
                const ImVec2 d{std::cos(ang), std::sin(ang)};
                dl->AddLine(ImVec2{p.x + d.x * r * 0.76f, p.y + d.y * r * 0.76f}, ImVec2{p.x + d.x * r * 0.95f, p.y + d.y * r * 0.95f},
                            ui::col::kGold, 1.4f * s);
            }
            ui::roughDiamond(dl, p, r * 0.42f, 403, ui::lerpColor(ui::col::kEmber, ui::col::kGold, beat));
            continue;
        }

        ImU32 fill = IM_COL32(16, 12, 12, 245);
        ImU32 border = IM_COL32(78, 70, 64, 230);
        if (owned[i]) {
            fill = ui::lerpColor(rgb(c), IM_COL32(20, 8, 4, 255), 0.55f);
            border = rgb(c);
            ui::softBlot(dl, p, r * (n.kind == SkillNodeKind::Major ? 2.1f : 1.8f), 410 + static_cast<int>(i),
                         rgb(c, n.kind == SkillNodeKind::Major ? 0.32f : 0.2f), 4);
        } else if (buyable) {
            fill = IM_COL32(34, 24, 18, 250);
            border = ui::lerpColor(ui::col::kBronze, ui::col::kGold, beat);
            ui::softBlot(dl, p, r * (1.6f + 0.25f * beat), 410 + static_cast<int>(i),
                         ui::withAlpha(ui::col::kGold, n.kind == SkillNodeKind::Major ? 0.28f : 0.16f), 4);
        } else if (reachable) {
            border = rgb(c, 0.6f);
        }
        if (isHovered) {
            border = ui::lerpColor(border, IM_COL32(255, 255, 255, 255), 0.35f);
        }

        dl->AddCircleFilled(p, r, fill, 40);
        dl->AddCircle(p, r, border, 40, (n.kind == SkillNodeKind::Major ? 2.6f : 1.8f) * s);
        if (n.kind == SkillNodeKind::Major) {
            dl->AddCircle(p, r * 1.22f, ui::withAlpha(border, 0.75f), 48, 1.3f * s);
            dl->AddCircle(p, r * 0.7f, ui::withAlpha(border, 0.45f), 40, 1.0f * s);
            ui::roughDiamond(dl, p, r * 0.34f, 420 + static_cast<int>(i), owned[i] ? ui::col::kGold : ui::withAlpha(border, 0.8f));
        } else {
            ui::diamond(dl, p, r * 0.3f, owned[i] ? ui::col::kBone : ui::withAlpha(border, 0.6f));
        }

        // Its price, until it is paid: bright once he can.
        if (!owned[i]) {
            const bool major = n.kind == SkillNodeKind::Major;
            const float k = nodeScale * std::sqrt(skillZoom_);
            const float lit = buyable ? 1.0f : reachable ? 0.75f : 0.5f;
            const ImVec2 at{p.x + r * 0.8f + 7.0f * k, p.y - r * 0.8f - 3.0f * k};
            const float half = (major ? 9.0f : 7.5f) * k;
            hud_.image(dl, major ? ui::Art::PureNox : ui::Art::Nox, at, ImVec2{half, half}, ui::withAlpha(IM_COL32_WHITE, lit));
            char price[8];
            std::snprintf(price, sizeof(price), "%d", n.cost);
            const float size = 13.0f * k;
            const bool poor = state[i] == SkillUnlock::NoNox || state[i] == SkillUnlock::NoPureNox;
            ui::text(dl, ui::fonts().bold, size, ImVec2{at.x + half * 0.9f, at.y - size * 0.55f},
                     ui::withAlpha(poor ? IM_COL32(226, 112, 92, 255) : ui::col::kBone, lit), price);
        }

        if (static_cast<int>(i) == skillBurstNode_ && skillBurstTime_ < 0.7f) {
            const float t = skillBurstTime_ / 0.7f;
            dl->AddCircle(p, r * (1.0f + 2.2f * t), ui::withAlpha(ui::col::kGold, 1.0f - t), 48, 3.0f * s * (1.0f - t) + 1.0f);
        }
    }

    // Names, over whatever is next to them: majors always, minors once zoomed in a little or hovered.
    for (size_t i = 0; i < count; ++i) {
        const SkillNode& n = skillTree_.nodes[i];
        const bool major = n.kind == SkillNodeKind::Major;
        if (n.kind == SkillNodeKind::Origin || (!major && skillZoom_ < 1.15f && static_cast<int>(i) != hovered)) {
            continue;
        }
        const bool reachable = state[i] == SkillUnlock::Ok || state[i] == SkillUnlock::NoNox || state[i] == SkillUnlock::NoPureNox;
        const ImVec2 p = toScreen(n.pos);
        const ImU32 color = owned[i] ? ui::col::kBone : reachable ? ui::col::kBoneDim : ui::withAlpha(ui::col::kBoneDim, 0.75f);
        ui::textCentered(dl, ui::fonts().heading, (major ? 14.5f : 12.0f) * nodeScale * std::sqrt(skillZoom_), p.x, p.y + radiusOf(n) * (major ? 1.3f : 1.15f), color,
                         n.name.c_str(), 1.5f);
    }

    // Input: buy, pan (drag empty space with LMB, or anywhere with RMB), zoom toward the cursor.
    if (ImGui::IsWindowHovered() && !overColumn) {
        if (hovered >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            tryUnlockSkill(hovered);
        } else if (hovered < 0 && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            skillPan_ = {0.0f, 0.0f};
            skillZoom_ = 1.0f;
        } else if ((hovered < 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) || ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
            skillDragging_ = true;
        }
        if (io.MouseWheel != 0.0f) {
            const float next = std::clamp(skillZoom_ * std::pow(1.12f, io.MouseWheel), kZoomMin, kZoomMax);
            const ImVec2 rest{cx, (fitTop + fitBottom) * 0.5f};
            // Keep the tree point under the cursor where it is.
            const float k = next / skillZoom_;
            skillPan_.x = io.MousePos.x - rest.x - (io.MousePos.x - rest.x - skillPan_.x) * k;
            skillPan_.y = io.MousePos.y - rest.y - (io.MousePos.y - rest.y - skillPan_.y) * k;
            skillZoom_ = next;
        }
    }
    if (skillDragging_) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
            skillPan_.x += io.MouseDelta.x;
            skillPan_.y += io.MouseDelta.y;
        } else {
            skillDragging_ = false;
        }
    }
    const float panLimit = std::max(viewport->WorkSize.x, viewport->WorkSize.y) * 0.6f * skillZoom_;
    skillPan_.x = std::clamp(skillPan_.x, -panLimit, panLimit);
    skillPan_.y = std::clamp(skillPan_.y, -panLimit, panLimit);
    if (ImGui::IsKeyPressed(ImGuiKey_Home, false)) {
        skillPan_ = {0.0f, 0.0f};
        skillZoom_ = 1.0f;
    }

    // Header: title, level and XP, the wallet.
    ui::softBlot(dl, ImVec2{cx, vpMin.y + 50.0f * s}, 300.0f * s, 404, IM_COL32(5, 4, 5, 200), 5);
    ui::textCentered(dl, ui::fonts().title, 30.0f * s, cx, vpMin.y + 16.0f * s, ui::col::kBone, "THE PYRE", 1.5f);
    const int xpNext = xpToNextLevel(run_.level, tuning_.economy);
    char line[96];
    std::snprintf(line, sizeof(line), "LEVEL %d   \xC2\xB7   %d / %d XP", run_.level, run_.xp, xpNext);
    ui::textCentered(dl, ui::fonts().heading, 14.0f * s, cx, vpMin.y + 58.0f * s, ui::col::kBoneDim, line, 1.5f);
    {
        const float w = 220.0f * s;
        const ImVec2 bMin{cx - w * 0.5f, vpMin.y + 80.0f * s};
        const ImVec2 bMax{bMin.x + w, bMin.y + 4.0f * s};
        dl->AddRectFilled(bMin, bMax, IM_COL32(20, 14, 12, 230));
        const float pct = xpNext > 0 ? std::clamp(static_cast<float>(run_.xp) / static_cast<float>(xpNext), 0.0f, 1.0f) : 0.0f;
        dl->AddRectFilled(bMin, ImVec2{bMin.x + w * pct, bMax.y}, ui::col::kGold);
    }
    struct Chip {
        const char* label;
        int value;
        ui::Art art;
        float half;
        float x;
    };
    const Chip chips[2] = {{"NOX", run_.nox, ui::Art::Nox, 13.0f, -120.0f}, {"PURE NOX", run_.pureNox, ui::Art::PureNox, 15.0f, 50.0f}};
    for (const Chip& chip : chips) {
        const ImVec2 at{cx + chip.x * s, vpMin.y + 96.0f * s};
        hud_.image(dl, chip.art, ImVec2{at.x - 5.0f * s, at.y + 11.0f * s}, ImVec2{chip.half * s, chip.half * s});
        char v[16];
        std::snprintf(v, sizeof(v), "%d", chip.value);
        ui::text(dl, ui::fonts().bold, 19.0f * s, ImVec2{at.x + 12.0f * s, at.y}, ui::col::kBone, v);
        const ImVec2 vs = ui::textSize(ui::fonts().bold, 19.0f * s, v);
        ui::text(dl, ui::fonts().heading, 11.0f * s, ImVec2{at.x + 17.0f * s + vs.x, at.y + 6.0f * s}, ui::col::kBoneDim,
                 chip.label);
    }

    // A tree dragged this far goes under what he carries, not through it.
    dl->AddRectFilled(vpMin, ImVec2{column.x + 0.8f * columnWidth, vpMax.y}, IM_COL32(5, 4, 5, 215));
    dl->AddRectFilledMultiColor(ImVec2{column.x + 0.8f * columnWidth, vpMin.y}, ImVec2{treeLeft + 26.0f * s, vpMax.y}, IM_COL32(5, 4, 5, 215), IM_COL32(5, 4, 5, 0),
                                IM_COL32(5, 4, 5, 0), IM_COL32(5, 4, 5, 215));
    const float under = drawPassiveCard(dl, column, columnWidth, s, time);
    ImVec2 curseSpot{};
    const float curseTop = under + 14.0f * s;
    const std::optional<CurseSlot> curse =
        drawCursePanel(dl, ImVec2{column.x, curseTop}, ImVec2{treeLeft, std::min(vpMax.y - 20.0f * s, curseTop + 372.0f * s)}, s, curseSpot);

    // Footer: how to use it.
    char help[160];
    std::snprintf(help, sizeof(help),
                  "CLICK A LIT NODE TO BUY   \xC2\xB7   DRAG TO MOVE   \xC2\xB7   WHEEL TO ZOOM   \xC2\xB7   HOME TO RECENTRE");
    ui::textCentered(dl, ui::fonts().heading, 12.0f * s, cx, vpMax.y - 30.0f * s, ui::withAlpha(ui::col::kBoneDim, 0.85f), help);
    ImGui::SetCursorScreenPos(ImVec2{vpMax.x - 190.0f * s, vpMax.y - 62.0f * s});
    if (ui::menuButton("CLOSE", 20.0f * s, 160.0f * s, s, false)) {
        closeSkillTree();
    }

    // Tooltip: what the node does, with the live numbers.
    if (hovered >= 0) {
        const SkillNode& n = skillTree_.nodes[static_cast<size_t>(hovered)];
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22.0f);
        ImGui::PushFont(ui::fonts().heading, 19.0f);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(rgb(nodeColor(n))), "%s", n.name.c_str());
        ImGui::PopFont();
        if (n.kind != SkillNodeKind::Origin) {
            ImGui::TextDisabled("%s  \xC2\xB7  %s", n.kind != SkillNodeKind::Major ? "MINOR" : n.cost > 1 ? "CAPSTONE" : "MAJOR", branchLabel(skillTree_, n));
        }
        ImGui::Spacing();
        ImGui::TextUnformatted(describeSkill(n.desc, tuning_).c_str());

        // Before -> after for each number it changes.
        bool anyNumber = false;
        SkillTreeState with = run_.skills;
        const bool ownsIt = ownsSkill(with, n.id);
        if (!ownsIt) {
            with.owned.push_back(n.id);
        }
        const Tuning after = applySkillEffects(tuningBase_, skillTree_, with);
        for (const SkillEffect& e : n.effects) {
            if (e.isFlag) {
                continue;
            }
            if (!anyNumber) {
                ImGui::Spacing();
                anyNumber = true;
            }
            const std::string now = formatTuningValue(tuning_, e.key);
            const std::string next = formatTuningValue(after, e.key);
            if (ownsIt) {
                ImGui::TextColored(ImVec4{0.95f, 0.75f, 0.4f, 1.0f}, "%s: %s", e.label.c_str(), now.c_str());
            } else {
                ImGui::TextColored(ImVec4{0.95f, 0.75f, 0.4f, 1.0f}, "%s: %s \xE2\x86\x92 %s", e.label.c_str(), now.c_str(),
                                   next.c_str());
            }
        }

        // And what that is worth in a fight.
        if (!ownsIt) {
            for (const std::string& line : skillPayoffs(tuning_, after, "\xE2\x86\x92")) {
                ImGui::TextColored(ImVec4{0.72f, 0.86f, 0.62f, 1.0f}, "%s", line.c_str());
            }
        }

        if (n.kind != SkillNodeKind::Origin) {
            ImGui::Spacing();
            const bool major = n.kind == SkillNodeKind::Major;
            const int cost = n.cost;
            switch (state[static_cast<size_t>(hovered)]) {
            case SkillUnlock::Owned:
                ImGui::TextColored(ImVec4{1.0f, 0.6f, 0.2f, 1.0f}, "Owned");
                break;
            case SkillUnlock::Ok:
                ImGui::TextColored(ImVec4{0.93f, 0.75f, 0.36f, 1.0f}, "Click to buy: %d %s", cost, major ? "Pure Nox" : "Nox");
                break;
            case SkillUnlock::NoNox:
                ImGui::TextColored(ImVec4{0.85f, 0.35f, 0.3f, 1.0f}, "Needs %d Nox (you have %d)", cost, run_.nox);
                break;
            case SkillUnlock::NoPureNox:
                ImGui::TextColored(ImVec4{0.85f, 0.35f, 0.3f, 1.0f}, "Needs %d Pure Nox (you have %d). Pure Nox comes every %d levels.",
                                   cost, run_.pureNox, tuning_.economy.pureNoxEveryLevels);
                break;
            case SkillUnlock::NotLinked:
                ImGui::TextDisabled("Buy a node linked to it first. Costs %d %s.", cost, major ? "Pure Nox" : "Nox");
                break;
            case SkillUnlock::NotANode:
                break;
            }
        }
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
    if (curse) {
        drawCurseDetail(dl, *curse, curseSpot, s);
    }
    ImGui::End();
}

} // namespace nine
