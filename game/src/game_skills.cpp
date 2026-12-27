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
#include <string_view>
#include <utility>
#include <vector>

namespace nine {
namespace {

constexpr float kZoomMin = 0.6f;
constexpr float kZoomMax = 1.8f;
constexpr float kTreeHalfWidth = 10.8f; ///< Tree units the default view fits, frames and names included.
constexpr float kTreeHalfHeight = 6.5f;
/// The holes in the frames (render_frames.py), of half the picture: ring 0.80 / 1.15, ring_level 0.82 / 1.15, ring_ult 0.72 / 1.2.
constexpr float kRingHole = 0.696f;
constexpr float kRingLevelHole = 0.713f;
constexpr float kRingUltHole = 0.600f;
constexpr float kGainSize = 15.5f; ///< The letters under a minor.

ImU32 rgb(const std::array<int, 3>& c, float alpha = 1.0f) {
    return IM_COL32(c[0], c[1], c[2], static_cast<int>(255.0f * std::clamp(alpha, 0.0f, 1.0f)));
}

const char* branchLabel(const SkillTree& tree, const SkillNode& node) {
    const SkillBranch* b = tree.branch(node.branch);
    return b != nullptr && !b->name.empty() ? b->name.c_str() : "Bridge";
}

/// How a node stands: what it is and what he can do about it.
struct NodeLook {
    bool owned = false;
    bool buyable = false;
    bool reachable = false; ///< Next to one he owns, whether or not he can pay.
    bool hovered = false;
};

ImVec2 along(ImVec2 a, ImVec2 b, float t) {
    return ImVec2{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}

/// A crack in the rock from one node to the next: cold, alight as far as he can go, or full of melt.
void drawSeam(ImDrawList* dl, const ui::Hud& hud, ImVec2 a, ImVec2 b, ImU32 color, bool owned, bool open, int seed, float k, float time) {
    const ImVec2 ends[2] = {a, b};
    const auto crack = [&](ImU32 ink, float width) { ui::roughPolyline(dl, ends, 2, false, seed, 2.2f * k, 13.0f * k, ink, width * k); };
    const float length = std::hypot(b.x - a.x, b.y - a.y);
    crack(IM_COL32(0, 0, 0, 150), 8.0f);
    crack(IM_COL32(52, 45, 42, 255), 5.2f);
    crack(IM_COL32(14, 10, 10, 255), 3.4f);
    if (owned) {
        crack(ui::withAlpha(color, 0.16f), 15.0f);
        crack(ui::withAlpha(color, 0.30f), 8.0f);
        crack(ui::lerpColor(color, ui::col::kEmber, 0.4f), 3.4f);
        crack(IM_COL32(255, 226, 150, 235), 1.3f);
    } else if (open) {
        crack(ui::withAlpha(color, 0.10f), 11.0f);
        crack(ui::withAlpha(color, 0.45f), 1.8f);
    }
    if (owned || open) { // the fire runs outward: a stream in what he has, one spark where he could go
        const int sparks = owned ? std::max(1, static_cast<int>(length / (52.0f * k))) : 1;
        for (int i = 0; i < sparks; ++i) {
            const float t = std::fmod(time * (owned ? 42.0f : 30.0f) * k / std::max(1.0f, length) + (static_cast<float>(i) + ui::hash01(seed, 3)) / static_cast<float>(sparks), 1.0f);
            const float fade = std::min(1.0f, 5.0f * std::min(t, 1.0f - t));
            const float half = (owned ? 9.0f : 8.0f) * k;
            hud.image(dl, ui::Art::Glow, along(a, b, t), ImVec2{half, half}, ui::withAlpha(owned ? IM_COL32(255, 206, 120, 255) : color, (owned ? 0.75f : 0.6f) * fade));
        }
    }
}

/// A major, the heart, or the passive on its card: an emblem in a frame of rock. `r`: of the picture inside it.
void drawEmblem(ImDrawList* dl, const ui::Hud& hud, int icon, ui::Art frame, float hole, ImVec2 p, float r, ImU32 color, const NodeLook& look, float beat) {
    const float half = r / hole;
    const auto heat = static_cast<ui::Art>(static_cast<int>(frame) + 1);
    const float glow = look.owned ? 0.50f + 0.08f * beat : look.buyable ? 0.26f + 0.24f * beat : look.reachable ? 0.12f : 0.0f;
    hud.image(dl, ui::Art::Glow, p, ImVec2{half * 1.75f, half * 1.75f}, ui::withAlpha(look.buyable ? ui::col::kGold : color, glow));
    dl->AddCircleFilled(p, r * 1.06f, IM_COL32(9, 6, 7, 255), 48);
    const int stone = look.owned ? 255 : look.reachable ? 245 : 190;
    if (look.owned) {
        hud.tileDisc(dl, ui::Art::SkillEmblems, icon, p, r * 1.04f);
    } else {
        hud.tileDisc(dl, ui::Art::SkillEmblemsCold, icon, p, r * 1.04f, IM_COL32(stone, stone, stone, 255));
        hud.tileDisc(dl, ui::Art::SkillEmblems, icon, p, r * 1.04f, ui::withAlpha(IM_COL32_WHITE, look.buyable ? 0.30f + 0.30f * beat : look.reachable ? 0.10f : 0.0f));
    }
    hud.image(dl, frame, p, ImVec2{half, half}, IM_COL32(stone, stone, stone, 255));
    hud.image(dl, heat, p, ImVec2{half, half}, ui::withAlpha(IM_COL32_WHITE, look.owned ? 0.95f : look.buyable ? 0.35f + 0.45f * beat : look.hovered ? 0.25f : 0.0f));
}

/// A minor: the sign of what it works on.
void drawSign(ImDrawList* dl, const ui::Hud& hud, int icon, ImVec2 p, float r, ImU32 color, const NodeLook& look, float beat) {
    const float half = r / kRingHole;
    const float glow = look.owned ? 0.34f : look.buyable ? 0.14f + 0.20f * beat : 0.0f;
    hud.image(dl, ui::Art::Glow, p, ImVec2{half * 1.6f, half * 1.6f}, ui::withAlpha(look.buyable ? ui::col::kGold : color, glow));
    dl->AddCircleFilled(p, r * 1.08f, IM_COL32(12, 9, 9, 255), 40);
    if (look.owned) {
        hud.image(dl, ui::Art::Glow, p, ImVec2{r * 1.25f, r * 1.25f}, ui::withAlpha(color, 0.38f));
    }
    ImU32 ink = IM_COL32(124, 115, 109, 255);
    if (look.owned) {
        ink = ui::lerpColor(color, IM_COL32(255, 244, 214, 255), 0.62f);
    } else if (look.buyable) {
        ink = ui::lerpColor(ui::col::kBone, ui::col::kGold, beat);
    } else if (look.reachable) {
        ink = ui::lerpColor(color, IM_COL32(190, 178, 166, 255), 0.5f);
    }
    if (look.hovered) {
        ink = ui::lerpColor(ink, IM_COL32_WHITE, 0.4f);
    }
    hud.tile(dl, ui::Art::SkillSigns, icon, ImVec2{p.x, p.y + 0.06f * r}, r * 0.82f, IM_COL32(0, 0, 0, 170));
    hud.tile(dl, ui::Art::SkillSigns, icon, p, r * 0.82f, ink);
    const int stone = look.owned ? 255 : look.reachable ? 215 : 140;
    hud.image(dl, ui::Art::Ring, p, ImVec2{half, half}, IM_COL32(stone, stone, stone, 255));
    hud.image(dl, ui::Art::RingHeat, p, ImVec2{half, half}, ui::withAlpha(IM_COL32_WHITE, look.owned ? 0.85f : look.buyable ? 0.30f + 0.40f * beat : look.hovered ? 0.25f : 0.0f));
}

/// A small iron plate for what stands on a node's rim.
void drawPlate(ImDrawList* dl, ImVec2 c, float halfWidth, float halfHeight, ImU32 rim, float k) {
    const ImVec2 a{c.x - halfWidth, c.y - halfHeight};
    const ImVec2 b{c.x + halfWidth, c.y + halfHeight};
    dl->AddRectFilled(ImVec2{a.x - 1.5f * k, a.y - 1.5f * k}, ImVec2{b.x + 1.5f * k, b.y + 1.5f * k}, IM_COL32(0, 0, 0, 150), halfHeight + 1.5f * k);
    dl->AddRectFilled(a, b, IM_COL32(20, 15, 15, 250), halfHeight);
    dl->AddRect(a, b, rim, halfHeight, ImDrawFlags_None, std::max(1.0f, 1.1f * k));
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

    // Framed as the majors are, and always alight.
    if (passive.icon >= 0) {
        drawEmblem(dl, hud_, passive.icon, ui::Art::RingLevel, kRingLevelHole, ImVec2{at.x + 42.0f * s, at.y + 46.0f * s}, 23.0f * s, ui::col::kEmber,
                   {true, false, false, false}, 0.5f + 0.5f * std::sin(time * 2.2f));
    }

    ui::text(dl, ui::fonts().heading, 11.0f * s, ImVec2{left, at.y + 13.0f * s}, ui::col::kEmber, "PASSIVE  \xC2\xB7  ALWAYS ACTIVE");
    ui::text(dl, ui::fonts().heading, 19.0f * s, ImVec2{left, at.y + 28.0f * s}, ui::col::kBone, passive.name.c_str());
    dl->AddText(body, bodySize, ImVec2{left, at.y + 54.0f * s}, ui::col::kBoneDim, desc.c_str(), nullptr, wrap);
    if (passive.action == "finisher") {
        const std::string key = "Press " + actionKeyLabels_[static_cast<size_t>(Action::Finisher)];
        ui::text(dl, ui::fonts().bold, 13.0f * s, ImVec2{left, at.y + 60.0f * s + descHeight}, ui::col::kGold, key.c_str());
    }
    return max.y;
}

void GameApp::drawSkillDetail(ImDrawList* dl, int node, SkillUnlock state, ImVec2 spot, float clear, float s) {
    const SkillNode& n = skillTree_.nodes[static_cast<size_t>(node)];
    const SkillBranch* branch = skillTree_.branch(n.branch);
    const ImU32 color = branch != nullptr ? rgb(branch->color) : ui::col::kBronze;
    const bool major = n.kind == SkillNodeKind::Major;
    const bool isOwned = state == SkillUnlock::Owned || n.kind == SkillNodeKind::Origin;
    const std::string arrow = "\xE2\x86\x92";

    // Before -> after for each number it changes, and what that is worth in a fight.
    SkillTreeState with = run_.skills;
    if (!isOwned) {
        with.owned.push_back(n.id);
    }
    const Tuning after = applySkillEffects(tuningBase_, skillTree_, with);
    std::vector<std::pair<std::string, std::string>> rows;
    for (const SkillEffect& e : n.effects) {
        if (!e.isFlag) {
            const std::string now = formatTuningValue(tuning_, e.key);
            rows.emplace_back(e.label, isOwned ? now : now + "  " + arrow + "  " + formatTuningValue(after, e.key));
        }
    }
    const std::vector<std::string> payoffs = isOwned ? std::vector<std::string>{} : skillPayoffs(tuning_, after, arrow);

    const std::string coin = major ? "Pure Nox" : "Nox";
    const std::string cost = std::to_string(n.cost) + " " + coin;
    std::string call;
    ImU32 callColor = ui::col::kBoneDim;
    switch (state) {
    case SkillUnlock::Owned:
        call = "Owned";
        callColor = ui::col::kEmber;
        break;
    case SkillUnlock::Ok:
        call = "Click to buy: " + cost;
        callColor = ui::col::kGold;
        break;
    case SkillUnlock::NoNox:
        call = "Needs " + cost + " (you have " + std::to_string(run_.nox) + ")";
        callColor = IM_COL32(232, 116, 96, 255);
        break;
    case SkillUnlock::NoPureNox:
        call = "Needs " + cost + " (you have " + std::to_string(run_.pureNox) + "). Pure Nox comes every " + std::to_string(tuning_.economy.pureNoxEveryLevels) + " levels.";
        callColor = IM_COL32(232, 116, 96, 255);
        break;
    case SkillUnlock::NotLinked:
        call = "Buy a node linked to it first. Costs " + cost + ".";
        break;
    case SkillUnlock::NotANode:
        break;
    }

    const ui::Fonts& f = ui::fonts();
    const float width = 356.0f * s;
    const float pad = 22.0f * s;
    const float wrap = width - 2.0f * pad;
    const float bodySize = 17.0f * s;
    const float rowHeight = 22.0f * s;
    const auto tall = [&](ImFont* font, float size, const std::string& what) { return what.empty() ? 0.0f : font->CalcTextSizeA(size, 1.0e6f, wrap, what.c_str()).y; };
    const std::string desc = describeSkill(n.desc, tuning_);
    const float descHeight = tall(f.body, bodySize, desc);
    const float callHeight = tall(f.semibold, bodySize, call);
    const float gap = 10.0f * s;
    const float rowsHeight = rows.empty() ? 0.0f : gap + rowHeight * static_cast<float>(rows.size());
    const float payoffHeight = payoffs.empty() ? 0.0f : gap + rowHeight * static_cast<float>(payoffs.size());
    const float height = 92.0f * s + descHeight + rowsHeight + payoffHeight + (call.empty() ? 0.0f : 2.0f * gap + callHeight) + 20.0f * s;

    // Beside the node: on its right if there is room, and never over it.
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float margin = 14.0f * s;
    const bool onRight = spot.x + clear + width + margin <= vp->WorkPos.x + vp->WorkSize.x;
    const ImVec2 at{onRight ? spot.x + clear : std::max(vp->WorkPos.x + margin, spot.x - clear - width),
                    std::max(vp->WorkPos.y + margin, std::min(spot.y - 60.0f * s, vp->WorkPos.y + vp->WorkSize.y - margin - height))};
    dl->AddRectFilled(at, {at.x + width, at.y + height}, IM_COL32(9, 7, 8, 240)); // the tree must not show through
    ui::framedPanel(dl, at, {at.x + width, at.y + height}, s, color);

    const ImVec2 mark{at.x + pad + 28.0f * s, at.y + 49.0f * s};
    const NodeLook look{isOwned, false, true, false};
    if (n.kind == SkillNodeKind::Minor) {
        drawSign(dl, hud_, n.icon, mark, 22.0f * s, color, look, 0.0f);
    } else {
        drawEmblem(dl, hud_, n.icon, ui::Art::RingLevel, kRingLevelHole, mark, 24.0f * s, color, look, 0.0f);
    }
    const float left = at.x + pad + 74.0f * s;
    ui::text(dl, f.heading, 21.0f * s, {left, at.y + 24.0f * s}, ui::col::kBone, n.name.c_str());
    if (n.kind != SkillNodeKind::Origin) {
        const std::string kind = std::string(!major ? "Minor" : n.cost > 1 ? "Capstone" : "Major") + "  \xC2\xB7  " + branchLabel(skillTree_, n);
        ui::text(dl, f.semibold, 17.0f * s, {left, at.y + 50.0f * s}, color, kind.c_str());
    }

    float y = at.y + 92.0f * s;
    dl->AddText(f.body, bodySize, {at.x + pad, y}, ui::col::kBone, desc.c_str(), nullptr, wrap);
    y += descHeight;
    if (!rows.empty()) {
        y += gap;
        for (const auto& [label, value] : rows) {
            const ImVec2 dim = ui::textSize(f.semibold, bodySize, value.c_str());
            dl->AddText(f.body, bodySize, {at.x + pad, y}, ui::col::kBoneDim, label.c_str());
            dl->AddText(f.semibold, bodySize, {at.x + width - pad - dim.x, y}, ui::col::kGold, value.c_str());
            y += rowHeight;
        }
    }
    if (!payoffs.empty()) {
        y += gap;
        for (const std::string& line : payoffs) {
            dl->AddText(f.semibold, bodySize, {at.x + pad, y}, IM_COL32(184, 219, 158, 255), line.c_str());
            y += rowHeight;
        }
    }
    if (!call.empty()) {
        y += gap;
        dl->AddLine({at.x + pad, y}, {at.x + width - pad, y}, ui::withAlpha(color, 0.35f), s);
        dl->AddText(f.semibold, bodySize, {at.x + pad, y + 0.8f * gap}, callColor, call.c_str(), nullptr, wrap);
    }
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
    const float unit = 0.5f * std::min((vpMax.x - treeLeft) / kTreeHalfWidth, (fitBottom - fitTop) / kTreeHalfHeight) * skillZoom_;
    const float nodeScale = std::min(s, unit / skillZoom_ / 42.0f); // or they grow into each other
    const float k = nodeScale * std::sqrt(skillZoom_);              // everything drawn on the tree
    hud_.image(dl, ui::Art::Glow, center, ImVec2{unit * 10.5f, unit * 7.0f}, ui::withAlpha(ui::col::kEmberDeep, 0.13f));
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
        return rgb(b != nullptr ? b->color : std::array<int, 3>{196, 146, 86});
    };
    const auto capstone = [](const SkillNode& n) { return n.kind == SkillNodeKind::Major && n.cost > 1; };
    // Of the picture inside the frame.
    const auto radiusOf = [&](const SkillNode& n) {
        const float base = n.kind == SkillNodeKind::Origin ? 31.0f : capstone(n) ? 33.0f : n.kind == SkillNodeKind::Major ? 28.0f : 18.5f;
        return base * k;
    };
    // And how far its rock reaches.
    const auto reachOf = [&](const SkillNode& n) { return radiusOf(n) * (n.kind == SkillNodeKind::Minor ? 1.24f : capstone(n) || n.kind == SkillNodeKind::Origin ? 1.28f : 1.22f); };

    // Hover (nearest node under the pointer).
    int hovered = skillForceHover_; // dev: --skillview (scripted tooltip screenshots)
    if (hovered < 0 && ImGui::IsWindowHovered() && !skillDragging_ && !overColumn) {
        float best = 1.0e9f;
        for (size_t i = 0; i < count; ++i) {
            const ImVec2 p = toScreen(skillTree_.nodes[i].pos);
            const float dx = io.MousePos.x - p.x;
            const float dy = io.MousePos.y - p.y;
            const float r = reachOf(skillTree_.nodes[i]) + 2.0f * s;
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

    // Each branch's name stands by its capstone: over it where the branch runs sideways, else beside it.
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
        const float size = 23.0f * k;
        const ImVec2 dim = ui::textSize(ui::fonts().heading, size, upper);
        const ImVec2 p = toScreen(tip->pos);
        ImVec2 at{p.x - 0.5f * dim.x, p.y - radiusOf(*tip) * 1.72f - dim.y};
        if (std::abs(tip->pos.y) > 0.8f * std::abs(tip->pos.x)) {
            const float away = radiusOf(*tip) * 1.55f + 0.5f * size;
            at = ImVec2{tip->pos.x < 0.0f ? p.x - away - dim.x : p.x + away, p.y - 0.5f * dim.y};
        }
        ui::glowText(dl, ui::fonts().heading, size, at, rgb(b.color, 0.92f), rgb(b.color, 0.18f), 5.0f * s, upper);
    }

    // Links, the cold ones under the lit.
    for (int pass = 0; pass < 3; ++pass) {
        for (size_t i = 0; i < count; ++i) {
            for (const int j : skillTree_.nodes[i].neighbours) {
                const auto to = static_cast<size_t>(j);
                const bool both = owned[i] && owned[to];
                const bool open = owned[i] != owned[to];
                if (to <= i || pass != (both ? 2 : open ? 1 : 0)) {
                    continue;
                }
                // From the end nearer the fire.
                const bool outward = owned[i] != owned[to] ? static_cast<bool>(owned[i]) : glm::length(skillTree_.nodes[i].pos) <= glm::length(skillTree_.nodes[to].pos);
                const SkillNode& from = skillTree_.nodes[outward ? i : to];
                const SkillNode& outer = skillTree_.nodes[outward ? to : i];
                drawSeam(dl, hud_, toScreen(from.pos), toScreen(outer.pos), nodeColor(outer), both, open, static_cast<int>(i * 31 + to), k, time);
            }
        }
    }

    // Nodes.
    for (size_t i = 0; i < count; ++i) {
        const SkillNode& n = skillTree_.nodes[i];
        const ImVec2 p = toScreen(n.pos);
        const float r = radiusOf(n);
        const ImU32 color = nodeColor(n);
        const bool major = n.kind == SkillNodeKind::Major;
        const bool buyable = state[i] == SkillUnlock::Ok;
        const NodeLook look{owned[i], buyable, buyable || state[i] == SkillUnlock::NoNox || state[i] == SkillUnlock::NoPureNox, static_cast<int>(i) == hovered};
        const float beat = 0.5f + 0.5f * std::sin(time * (major ? 4.0f : 3.0f));

        if (n.kind == SkillNodeKind::Origin || capstone(n)) {
            if (look.owned) { // it burns
                const float a = n.kind == SkillNodeKind::Origin ? 0.75f : 0.6f;
                hud_.flameRing(dl, p, r * 1.16f, ui::withAlpha(ui::lerpColor(color, ui::col::kEmberDeep, 0.6f), a), ui::withAlpha(IM_COL32(255, 216, 132, 255), 0.8f * a), 9.0f, 0.13f * static_cast<float>(i));
            }
            drawEmblem(dl, hud_, n.icon, ui::Art::RingUlt, kRingUltHole, p, r, color, look, beat);
        } else if (major) {
            drawEmblem(dl, hud_, n.icon, ui::Art::RingLevel, kRingLevelHole, p, r, color, look, beat);
        } else {
            drawSign(dl, hud_, n.icon, p, r, color, look, beat);
        }
        if (static_cast<int>(i) == skillBurstNode_ && skillBurstTime_ < 0.7f) {
            const float t = skillBurstTime_ / 0.7f;
            const float flash = (1.0f - t) * (1.0f - t);
            hud_.image(dl, ui::Art::Glow, p, ImVec2{r * (2.0f + 2.5f * t), r * (2.0f + 2.5f * t)}, ui::withAlpha(IM_COL32(255, 226, 160, 255), flash));
            dl->AddCircle(p, r * (1.2f + 2.2f * t), ui::withAlpha(ui::col::kGold, 1.0f - t), 48, 3.0f * s * (1.0f - t) + 1.0f);
        }
        if (n.kind == SkillNodeKind::Origin) {
            continue;
        }

        const float lit = look.owned || look.buyable ? 1.0f : look.reachable ? 0.85f : 0.6f;
        const ImU32 rim = ui::withAlpha(look.owned ? color : look.buyable ? ui::col::kBronze : IM_COL32(92, 82, 76, 255), 0.9f);
        // Its price at the upper right, until it is paid: bright once he can.
        if (!look.owned) {
            const float half = (major ? 10.5f : 8.0f) * k;
            const float out = r * (capstone(n) ? 0.98f : 0.90f);
            const ImVec2 at{p.x + out, p.y - out};
            char price[8];
            std::snprintf(price, sizeof(price), "%d", n.cost);
            const float size = (major ? 15.0f : 13.0f) * k;
            const ImVec2 dim = ui::textSize(ui::fonts().bold, size, price);
            const bool poor = look.reachable && !look.buyable;
            drawPlate(dl, ImVec2{at.x + 0.5f * dim.x, at.y}, half + 0.5f * dim.x + 3.5f * k, half * 0.98f, rim, k);
            hud_.image(dl, major ? ui::Art::PureNox : ui::Art::Nox, at, ImVec2{half, half}, ui::withAlpha(IM_COL32_WHITE, lit));
            dl->AddText(ui::fonts().bold, size, ImVec2{at.x + half * 0.86f, at.y - 0.5f * dim.y}, ui::withAlpha(poor ? IM_COL32(232, 116, 96, 255) : ui::col::kBone, lit), price);
        }
        if (major) {
            continue;
        }
        // What it gives hangs under it, and the mark at its upper left says how: sooner, longer, stronger, farther.
        const ImU32 ink = look.owned ? ui::lerpColor(color, IM_COL32(255, 240, 206, 255), 0.65f) : look.buyable ? ui::col::kGold : ui::withAlpha(ui::col::kBone, lit);
        if (n.mark >= 0) {
            const ImVec2 at{p.x - r * 0.90f, p.y - r * 0.90f};
            drawPlate(dl, at, 8.6f * k, 8.6f * k, rim, k);
            hud_.tile(dl, ui::Art::SkillSigns, n.mark, at, 6.8f * k, ink);
        }
        if (const std::string gain = skillGain(n); !gain.empty()) {
            const float size = kGainSize * k;
            const ImVec2 dim = ui::textSize(ui::fonts().semibold, size, gain.c_str());
            const ImVec2 at{p.x, p.y + r * 1.20f + 4.0f * k};
            drawPlate(dl, at, 0.5f * dim.x + 7.0f * k, 8.6f * k, rim, k);
            dl->AddText(ui::fonts().semibold, size, ImVec2{at.x - 0.5f * dim.x, at.y - 0.5f * dim.y}, ink, gain.c_str());
        }
    }

    // Names, over whatever is next to them: majors always, minors once zoomed in a little.
    for (size_t i = 0; i < count; ++i) {
        const SkillNode& n = skillTree_.nodes[i];
        const bool major = n.kind == SkillNodeKind::Major;
        if (n.kind == SkillNodeKind::Origin || (!major && skillZoom_ < 1.15f)) {
            continue;
        }
        const bool reachable = state[i] == SkillUnlock::Ok || state[i] == SkillUnlock::NoNox || state[i] == SkillUnlock::NoPureNox;
        const ImVec2 p = toScreen(n.pos);
        const ImU32 color = owned[i] ? ui::col::kBone : reachable ? ui::col::kBoneDim : ui::withAlpha(ui::col::kBoneDim, 0.8f);
        ui::textCentered(dl, ui::fonts().heading, (major ? 15.0f : 11.5f) * k, p.x, p.y + (major ? reachOf(n) + 4.0f * k : radiusOf(n) * 1.20f + 15.0f * k), color, n.name.c_str(), 1.5f);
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
            const float grow = next / skillZoom_;
            skillPan_.x = io.MousePos.x - rest.x - (io.MousePos.x - rest.x - skillPan_.x) * grow;
            skillPan_.y = io.MousePos.y - rest.y - (io.MousePos.y - rest.y - skillPan_.y) * grow;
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
    hud_.image(dl, ui::Art::Glow, ImVec2{cx, vpMin.y + 56.0f * s}, ImVec2{330.0f * s, 110.0f * s}, IM_COL32(5, 4, 5, 235));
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

    // A tree dragged or zoomed under the footer dims there, as it does under the title.
    dl->AddRectFilledMultiColor(ImVec2{treeLeft, vpMax.y - 52.0f * s}, vpMax, IM_COL32(5, 4, 5, 0), IM_COL32(5, 4, 5, 0), IM_COL32(5, 4, 5, 240), IM_COL32(5, 4, 5, 240));
    hud_.image(dl, ui::Art::Glow, ImVec2{treeLeft + 62.0f * s, vpMax.y - 62.0f * s}, ImVec2{130.0f * s, 110.0f * s}, IM_COL32(5, 4, 5, 255));
    hud_.image(dl, ui::Art::Glow, ImVec2{vpMax.x - 110.0f * s, vpMax.y - 46.0f * s}, ImVec2{150.0f * s, 70.0f * s}, IM_COL32(5, 4, 5, 255));

    // Footer: how to use it.
    char help[160];
    std::snprintf(help, sizeof(help),
                  "CLICK A LIT NODE TO BUY   \xC2\xB7   DRAG TO MOVE   \xC2\xB7   WHEEL TO ZOOM   \xC2\xB7   HOME TO RECENTRE");
    ui::textCentered(dl, ui::fonts().heading, 12.0f * s, cx, vpMax.y - 30.0f * s, ui::withAlpha(ui::col::kBoneDim, 0.85f), help);
    // What the marks mean.
    {
        static constexpr std::array<std::pair<std::string_view, const char*>, 4> kMarks{{{"stronger", "MORE"}, {"sooner", "SOONER"}, {"longer", "LONGER"}, {"farther", "FARTHER"}}};
        const float x = treeLeft + 34.0f * s;
        float y = vpMax.y - 98.0f * s;
        for (const auto& [mark, word] : kMarks) {
            const auto it = std::find(kSkillSigns.begin(), kSkillSigns.end(), mark);
            drawPlate(dl, ImVec2{x, y}, 9.0f * s, 9.0f * s, ui::col::kBorderDim, s);
            hud_.tile(dl, ui::Art::SkillSigns, static_cast<int>(it - kSkillSigns.begin()), ImVec2{x, y}, 7.0f * s, ui::col::kBone);
            const float size = 12.0f * s;
            ui::text(dl, ui::fonts().heading, size, ImVec2{x + 15.0f * s, y - 0.5f * ui::textSize(ui::fonts().heading, size, word).y}, ui::withAlpha(ui::col::kBoneDim, 0.9f), word);
            y += 23.0f * s;
        }
    }
    ImGui::SetCursorScreenPos(ImVec2{vpMax.x - 190.0f * s, vpMax.y - 62.0f * s});
    if (ui::menuButton("CLOSE", 20.0f * s, 160.0f * s, s, false)) {
        closeSkillTree();
    }

    if (hovered >= 0) {
        const SkillNode& n = skillTree_.nodes[static_cast<size_t>(hovered)];
        const float plate = n.kind == SkillNodeKind::Minor ? 0.5f * ui::textSize(ui::fonts().semibold, kGainSize * k, skillGain(n).c_str()).x + 7.0f * k : 0.0f;
        drawSkillDetail(dl, hovered, state[static_cast<size_t>(hovered)], toScreen(n.pos), std::max(reachOf(n), plate) + 12.0f * k, s);
    }
    if (curse) {
        drawCurseDetail(dl, *curse, curseSpot, s);
    }
    ImGui::End();
}

} // namespace nine
