// Curses on the screen: the slots of the HUD, the card of the stone at his feet, and their part of the hub on Tab
// (game_skills.cpp draws the rest of it).
#include "game_app.hpp"

#include "game_constants.hpp"
#include "ui/hud.hpp"
#include "ui/theme.hpp"
#include "ui/curse_art.hpp"
#include "nu/core/log.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace nine {
namespace {

const std::string& rankName(const CurseBook& book, int rank) {
    return book.ranks[static_cast<size_t>(std::clamp(rank, 1, kCurseRanks) - 1)];
}

/// "Restless  ·  active  ·  every 18 s"
std::string rankLine(const CurseBook& book, const Tuning& tuning, Curse v, int rank) {
    std::string line = rankName(book, rank) + (isActive(v) ? "  \xC2\xB7  active" : "  \xC2\xB7  passive");
    if (const float cooldown = curseCooldown(v, tuning); cooldown > 0.0f) {
        char every[32];
        std::snprintf(every, sizeof(every), "  \xC2\xB7  every %g s", cooldown);
        line += every;
    }
    return line;
}

/// The stone at his feet: what it is and what it does. Returns the height; `dl` null: only measures.
float stoneCard(ImDrawList* dl, const ui::Hud& hud, ImVec2 at, float width, float s, const CurseBook& book, const Tuning& tuning, Curse v, int rank,
                float below) {
    const CurseInfo& info = book[v];
    ImFont* body = ui::fonts().body;
    const float pad = 18.0f * s;
    const float wrap = width - 2.0f * pad;
    const std::string desc = describeCurse(info.desc, tuning, rank);
    const float bodySize = 16.5f * s;
    const float descHeight = body->CalcTextSizeA(bodySize, 1.0e6f, wrap, desc.c_str()).y;
    const float height = 80.0f * s + descHeight + 12.0f * s + below;
    if (dl == nullptr) {
        return height;
    }
    ui::framedPanel(dl, at, {at.x + width, at.y + height}, s, ui::rankColor(rank));
    ui::curseStone(dl, hud, v, {at.x + 46.0f * s, at.y + 41.0f * s}, 27.0f * s, rank, 1.0f);
    const float left = at.x + 86.0f * s;
    ui::text(dl, ui::fonts().heading, 19.0f * s, {left, at.y + 18.0f * s}, ui::col::kBone, info.name.c_str());
    ui::text(dl, ui::fonts().semibold, 16.0f * s, {left, at.y + 43.0f * s}, ui::rankColor(rank), rankLine(book, tuning, v, rank).c_str());
    dl->AddText(body, bodySize, {at.x + pad, at.y + 76.0f * s}, ui::col::kBone, desc.c_str(), nullptr, wrap);
    return height;
}

[[nodiscard]] float pulse(float time, float speed) {
    return 0.5f + 0.5f * std::sin(time * speed);
}

} // namespace

// --- HUD -------------------------------------------------------------------------------------------

void GameApp::drawCurseHud() {
    if (skillTreeOpen_) {
        return;
    }
    const float s = gui();
    const float time = static_cast<float>(ImGui::GetTime());
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const CursePlay& v = cursePlay_;
    // On from the abilities (Hud::drawAbilities), to their left; the passive ones in a row over them.
    const float right = vp->WorkPos.x + vp->WorkSize.x - 18.0f * s;
    const float bottom = vp->WorkPos.y + vp->WorkSize.y - 30.0f * s;
    const float beside = right - 351.0f * s;
    constexpr float kRadius = 28.0f;
    constexpr float kSmall = 19.0f;

    const auto lightOf = [&](size_t flash) { return 1.0f + v.flash.at(flash); };
    for (int i = 0; i < kActiveCurses; ++i) {
        const HeldCurse& held = run_.curses.active[static_cast<size_t>(i)];
        const ImVec2 c{beside - (58.0f + 72.0f * static_cast<float>(1 - i)) * s, bottom - 39.0f * s};
        const std::string& key = actionKeyLabels_[static_cast<size_t>(i == 0 ? Action::Curse1 : Action::Curse2)];
        const auto kind = curseFromId(held.id);
        if (!kind) {
            ui::curseHollow(dl, hud_, c, kRadius * s, 0.75f);
            ui::keyCap(dl, {c.x, bottom + 3.0f * s}, key.c_str(), 11.0f * s, s, ui::col::kBorderDim, ui::col::kBoneDim, 0.55f);
            continue;
        }
        const bool idle = *kind == Curse::SunkPan && sunkLoss() < 1.0f; // nothing to weigh yet
        const bool ready = held.cooldown <= 0.0f;
        ui::curseStone(dl, hud_, *kind, c, kRadius * s, held.rank, !ready ? 0.0f : idle ? 0.45f : lightOf(static_cast<size_t>(i)));
        if (!ready) {
            const float done = 1.0f - std::clamp(held.cooldown / std::max(curseCooldown(*kind, tuning_), 0.001f), 0.0f, 1.0f);
            dl->PathArcTo(c, (kRadius + 4.0f) * s, -1.5707963f, -1.5707963f + 6.2831853f * done, 40);
            dl->PathStroke(ui::withAlpha(ui::rankColor(held.rank), 0.85f), ImDrawFlags_None, 2.4f * s);
            char left[16];
            std::snprintf(left, sizeof(left), held.cooldown >= 1.0f ? "%.0f" : "%.1f", held.cooldown >= 1.0f ? std::ceil(held.cooldown) : held.cooldown);
            const float size = 21.0f * s;
            ui::textCentered(dl, ui::fonts().bold, size, c.x, c.y - 0.5f * size, ui::col::kBone, left, 1.5f);
        } else if (*kind == Curse::SunkPan && !idle) { // what it would weigh now
            char loss[16];
            std::snprintf(loss, sizeof(loss), "%.0f", sunkLoss());
            ui::textCentered(dl, ui::fonts().bold, 13.0f * s, c.x, c.y - (kRadius + 17.0f) * s, ui::col::kBloodBright, loss, 1.2f);
        }
        ui::rankPips(dl, {c.x, c.y + (kRadius - 1.0f) * s}, 2.6f * s, held.rank);
        ui::keyCap(dl, {c.x, bottom + 3.0f * s}, key.c_str(), 11.0f * s, s, ready ? ui::col::kBronze : ui::col::kBorderDim, ready ? ui::col::kBone : ui::col::kBoneDim);
    }

    const float rowY = bottom - 109.0f * s;
    const int passives = passiveSlots(tuning_);
    for (int i = 0; i < passives; ++i) {
        const HeldCurse& held = run_.curses.passive[static_cast<size_t>(i)];
        const ImVec2 c{beside - (139.0f - 48.0f * static_cast<float>(i)) * s, rowY};
        const auto kind = curseFromId(held.id);
        if (!kind) {
            ui::curseHollow(dl, hud_, c, kSmall * s, 0.6f);
            continue;
        }
        // Those that build up show how far they are.
        const CurseTuning& t = tuning_.curses;
        float filled = 1.0f; // of the ring round it
        bool ring = false;
        int count = 0;
        float light = 0.75f;
        switch (*kind) {
        case Curse::EndlessHunt:
            ring = v.hunt > 0;
            filled = v.huntLeft / std::max(0.01f, t.endlessHunt.seconds);
            count = v.hunt;
            light = v.hunt > 0 ? 1.0f : 0.5f;
            break;
        case Curse::FifthStroke:
            ring = true;
            filled = static_cast<float>(v.strokes) / static_cast<float>(std::max(1, t.fifthStroke.strokes - 1));
            light = filled >= 1.0f ? 1.2f + 0.2f * pulse(time, 9.0f) : 0.5f; // the next one counts
            break;
        case Curse::RiversCrust:
            ring = !v.crust;
            filled = v.unhurt / std::max(0.01f, t.riversCrust.seconds(held.rank));
            light = v.crust ? 1.0f : 0.35f;
            break;
        case Curse::SinnersThirst:
            ring = v.thirst > 0.0f;
            filled = v.thirst / std::max(0.01f, t.sinnersThirst.seconds);
            light = v.thirst > 0.0f ? 1.15f : 0.5f;
            break;
        default:
            break;
        }
        light += v.flash.at(static_cast<size_t>(kActiveCurses + i));
        ui::curseStone(dl, hud_, *kind, c, kSmall * s, held.rank, light);
        if (ring) {
            dl->PathArcTo(c, (kSmall + 3.0f) * s, -1.5707963f, -1.5707963f + 6.2831853f * std::clamp(filled, 0.0f, 1.0f), 32);
            dl->PathStroke(ui::rankColor(held.rank), ImDrawFlags_None, 2.0f * s);
        }
        if (count > 0) {
            char n[8];
            std::snprintf(n, sizeof(n), "%d", count);
            ui::text(dl, ui::fonts().bold, 12.0f * s, {c.x + 13.0f * s, c.y - 26.0f * s}, ui::col::kBone, n, 1.2f);
        }
        ui::rankPips(dl, {c.x, c.y + (kSmall + 2.0f) * s}, 2.0f * s, held.rank);
    }

    if (v.noteLeft > 0.0f && !v.note.empty()) {
        const float alpha = std::min(1.0f, v.noteLeft / 0.6f);
        const float size = 17.0f * s;
        const float width = ui::textSize(ui::fonts().semibold, size, v.note.c_str()).x;
        ui::text(dl, ui::fonts().semibold, size, {right - width, rowY - 48.0f * s}, ui::withAlpha(ui::col::kBone, alpha), v.note.c_str(), 1.4f);
    }

    if (v.halt > 0.0f) { // the count he stopped: it is scratched on, and with the last stroke it goes on
        const float done = 5.0f * (1.0f - v.halt / std::max(0.01f, v.haltTotal));
        const ImVec2 c{vp->WorkPos.x + 0.5f * vp->WorkSize.x, vp->WorkPos.y + 0.24f * vp->WorkSize.y};
        for (int i = 0; i < 5; ++i) {
            const float shown = std::clamp((done - static_cast<float>(i)) * 4.0f, 0.0f, 1.0f);
            const float x = c.x + (static_cast<float>(i) - 1.5f) * 17.0f * s;
            const ImVec2 a = i < 4 ? ImVec2{x, c.y - 24.0f * s} : ImVec2{c.x - 46.0f * s, c.y + 15.0f * s};
            const ImVec2 b = i < 4 ? ImVec2{x + 2.0f * s, c.y + 24.0f * s} : ImVec2{c.x + 46.0f * s, c.y - 15.0f * s};
            if (i < 4) {
                dl->AddLine(a, b, IM_COL32(190, 205, 220, 40), 3.0f * s);
            }
            if (shown > 0.0f) {
                const ImVec2 p[2] = {a, {a.x + (b.x - a.x) * shown, a.y + (b.y - a.y) * shown}};
                ui::roughPolyline(dl, p, 2, false, 540 + i, 0.5f * s, 16.0f * s, IM_COL32(10, 12, 16, 170), 7.0f * s);
                ui::roughPolyline(dl, p, 2, false, 540 + i, 0.5f * s, 16.0f * s, IM_COL32(214, 230, 248, 255), 3.4f * s);
            }
        }
    }
    if (screen_ == AppScreen::Playing && player_.tollPrompt < 0 && !player_.toll.active()) { // the key breaks a toll stone here
        drawCursePrompt(dl, s);
    }
}

void GameApp::drawCursePrompt(ImDrawList* dl, float s) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const std::string& key = actionKeyLabels_[static_cast<size_t>(Action::Interact)];
    const float keySize = 13.0f * s;
    const auto option = [&](ImVec2 at, const char* before, const std::string& what, ImU32 color, float held) {
        float x = at.x;
        if (before[0] != '\0') {
            ui::text(dl, ui::fonts().semibold, 16.0f * s, {x, at.y - 1.0f * s}, ui::col::kBoneDim, before);
            x += ui::textSize(ui::fonts().semibold, 16.0f * s, before).x + 7.0f * s;
        }
        const float w = ui::keyCapWidth(key.c_str(), keySize);
        const ImVec2 cap{x + 0.5f * w, at.y + 8.0f * s};
        ui::keyCap(dl, cap, key.c_str(), keySize, s, ui::col::kGold, ui::col::kBone);
        if (held > 0.0f) {
            dl->PathArcTo(cap, 17.0f * s, -1.5707963f, -1.5707963f + 6.2831853f * held, 32);
            dl->PathStroke(ui::col::kEmber, ImDrawFlags_None, 3.0f * s);
        }
        ui::text(dl, ui::fonts().semibold, 17.0f * s, {x + w + 9.0f * s, at.y - 2.0f * s}, color, what.c_str());
    };

    if (const CurseDrop* drop = curseNear()) {
        const auto kind = curseFromId(drop->stone.id);
        if (!kind) {
            return;
        }
        const CurseDeal deal = curseDeal(drop->stone, run_, tuning_);
        const std::string cost = std::to_string(deal.cost) + " Nox";
        std::string act;
        std::string why;
        bool can = true;
        switch (deal.offer) {
        case CurseOffer::Take: {
            const bool active = isActive(*kind);
            act = *kind == Curse::UnfinishedSentence ? "Take it" : "Take it, for good";
            why = std::string(*kind == Curse::UnfinishedSentence ? "It stays until it is used up. " : "It never comes off again. ") + std::to_string(freeSlots(run_.curses, tuning_, active)) + " of " +
                  std::to_string(active ? kActiveCurses : passiveSlots(tuning_)) + (active ? " active" : " passive") + " places free.";
            break;
        }
        case CurseOffer::Fuse:
            act = "Fuse with yours: " + rankName(curseBook_, deal.rank) + "  (" + cost + ")";
            break;
        case CurseOffer::FusePoor:
            why = "Fusing it with yours takes " + cost + ", you have " + std::to_string(run_.nox) + ".";
            can = false;
            break;
        case CurseOffer::Full:
            why = isActive(*kind) ? "Both active places are taken, for good." : "All passive places are taken, for good.";
            can = false;
            break;
        case CurseOffer::Whole:
            why = "Yours is Unbroken already.";
            can = false;
            break;
        }
        const float width = 372.0f * s;
        const float below = (30.0f + (can ? 27.0f : 0.0f) + (why.empty() ? 0.0f : 22.0f)) * s;
        const float height = stoneCard(nullptr, hud_, {}, width, s, curseBook_, tuning_, *kind, drop->stone.rank, below);
        const ImVec2 at{std::min(vp->WorkPos.x + 0.60f * vp->WorkSize.x, vp->WorkPos.x + vp->WorkSize.x - width - 18.0f * s),
                        vp->WorkPos.y + 0.42f * vp->WorkSize.y - 0.5f * height};
        stoneCard(dl, hud_, at, width, s, curseBook_, tuning_, *kind, drop->stone.rank, below);
        float y = at.y + height - below;
        if (!why.empty()) {
            ui::text(dl, ui::fonts().semibold, 15.5f * s, {at.x + 18.0f * s, y - 2.0f * s}, can ? ui::col::kGold : ui::col::kBloodBright, why.c_str());
            y += 22.0f * s;
        }
        if (can) {
            option({at.x + 18.0f * s, y}, "", act, deal.offer == CurseOffer::Fuse ? ui::rankColor(deal.rank) : ui::col::kBone, 0.0f);
            y += 27.0f * s;
        }
        option({at.x + 18.0f * s, y}, "Hold", "Burn it for " + std::to_string(burnWorth(drop->stone.rank, tuning_)) + " Nox", ui::col::kBoneDim,
               std::max(0.0f, cursePlay_.hold) / std::max(0.01f, tuning_.curses.burnSeconds));
        return;
    }
}

// --- In the hub ------------------------------------------------------------------------------------

std::optional<CurseSlot> GameApp::drawCursePanel(ImDrawList* dl, ImVec2 min, ImVec2 max, float s, ImVec2& spot) {
    ui::framedPanel(dl, min, max, s, ui::col::kBronze);
    const float left = min.x + 18.0f * s;
    const float right = max.x - 18.0f * s;
    ui::text(dl, ui::fonts().heading, 12.5f * s, {left, min.y + 14.0f * s}, ui::col::kBronze, "CURSES");
    const char* forGood = "PERMANENT";
    ui::text(dl, ui::fonts().heading, 10.5f * s, {right - ui::textSize(ui::fonts().heading, 10.5f * s, forGood).x, min.y + 15.0f * s},
             ui::withAlpha(ui::col::kBoneDim, 0.85f), forGood);

    const int passives = passiveSlots(tuning_);
    const float top = min.y + 36.0f * s;
    const float gap = 11.0f * s; // between the two sorts
    // Active ones are a fifth taller than the others.
    const float row = (max.y - 12.0f * s - top - gap) / (1.2f * static_cast<float>(kActiveCurses) + static_cast<float>(passives));
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const bool pointing = ImGui::IsWindowHovered() && !skillDragging_;
    std::optional<CurseSlot> hovered;
    float y = top;
    for (int i = 0; i < kActiveCurses + passives; ++i) {
        const CurseSlot slot = i < kActiveCurses ? CurseSlot{true, i} : CurseSlot{false, i - kActiveCurses};
        if (i == kActiveCurses) {
            dl->AddLine({left, y + 0.5f * gap}, {right, y + 0.5f * gap}, ui::withAlpha(ui::col::kBorderDim, 0.6f), s);
            y += gap;
        }
        const float height = slot.active ? 1.2f * row : row;
        const float cy = y + 0.5f * height;
        const HeldCurse& held = heldIn(run_.curses, slot);
        const auto kind = curseFromId(held.id);
        const bool over = kind && (curseForceHover_ == i || (curseForceHover_ < 0 && pointing && mouse.x > min.x && mouse.x < max.x && mouse.y >= y && mouse.y < y + height));
        const float radius = std::min(0.44f * height, slot.active ? 23.0f * s : 19.0f * s);
        const ImVec2 c{left + 22.0f * s, cy};
        const float textX = c.x + 34.0f * s;
        float end = right;
        if (slot.active) {
            const std::string& key = actionKeyLabels_[static_cast<size_t>(slot.index == 0 ? Action::Curse1 : Action::Curse2)];
            const float w = ui::keyCapWidth(key.c_str(), 13.0f * s);
            ui::keyCap(dl, {right - 0.5f * w, cy}, key.c_str(), 13.0f * s, s, kind ? ui::col::kBronze : ui::col::kBorderDim, kind ? ui::col::kBone : ui::col::kBoneDim,
                       kind ? 1.0f : 0.6f);
            end -= w + 8.0f * s;
        }
        if (!kind) {
            ui::curseHollow(dl, hud_, c, radius, 0.7f);
            ui::text(dl, ui::fonts().body, 15.5f * s, {textX, cy - 9.0f * s}, ui::withAlpha(ui::col::kBoneDim, 0.7f), slot.active ? "Free for an active one" : "Free for a passive one", 0.8f);
            y += height;
            continue;
        }
        const ImU32 color = ui::rankColor(held.rank);
        if (over) {
            hovered = slot;
            spot = {max.x, cy};
            const ImU32 lit = ui::withAlpha(color, 0.17f);
            const ImU32 none = ui::withAlpha(color, 0.0f);
            dl->AddRectFilledMultiColor({min.x + 5.0f * s, y + s}, {max.x - 5.0f * s, y + height - s}, lit, none, none, lit);
            dl->AddRectFilled({min.x + 5.0f * s, y + s}, {min.x + 7.5f * s, y + height - s}, color);
        }
        const bool ready = held.cooldown <= 0.0f;
        ui::curseStone(dl, hud_, *kind, c, radius * (over ? 1.06f : 1.0f), held.rank, !ready ? 0.15f : over ? 1.15f : 0.9f);
        // A long name gives way to the key beside it.
        const char* name = curseBook_[*kind].name.c_str();
        float size = 15.5f * s;
        size *= std::min(1.0f, (end - textX) / std::max(1.0f, ui::textSize(ui::fonts().heading, size, name).x));
        ui::text(dl, ui::fonts().heading, size, {textX, cy - 1.0f * s - size}, ui::col::kBone, name);
        std::string state = rankName(curseBook_, held.rank);
        if (!ready) {
            state += "  \xC2\xB7  ready in " + std::to_string(static_cast<int>(std::ceil(held.cooldown))) + " s";
        } else if (slot.active) {
            state += "  \xC2\xB7  ready";
        }
        ui::text(dl, ui::fonts().semibold, 15.0f * s, {textX, cy + 1.0f * s}, color, state.c_str());
        y += height;
    }

    // Only the keys can still be changed.
    if (hovered && hovered->active && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        std::swap(run_.curses.active[0], run_.curses.active[1]);
        std::swap(cursePlay_.flash[0], cursePlay_.flash[1]);
        sounds_.play(Sfx::UiHover);
    }
    return hovered;
}

void GameApp::drawCurseDetail(ImDrawList* dl, CurseSlot slot, ImVec2 spot, float s) {
    const HeldCurse& held = heldIn(run_.curses, slot);
    const auto kind = curseFromId(held.id);
    if (!kind) {
        return;
    }
    struct Row {
        std::string label;
        std::array<std::string, kCurseRanks> value;
        bool same = true; ///< At every rank.
    };
    const CurseInfo& info = curseBook_[*kind];
    std::vector<Row> rows;
    if (const float cooldown = curseCooldown(*kind, tuning_); cooldown > 0.0f) {
        char text[24];
        std::snprintf(text, sizeof(text), "%g s", cooldown);
        rows.push_back({"Cooldown", {text, text, text}, true});
    }
    for (const auto& [label, value] : info.stats) {
        Row row{label, {}, value.find('@') == std::string::npos};
        for (int rank = 1; rank <= kCurseRanks; ++rank) {
            row.value[static_cast<size_t>(rank - 1)] = describeCurse(value, tuning_, rank);
        }
        rows.push_back(std::move(row));
    }
    std::stable_partition(rows.begin(), rows.end(), [](const Row& row) { return !row.same; }); // what a rank changes comes first

    const ui::Fonts& f = ui::fonts();
    const ImU32 color = ui::rankColor(held.rank);
    const float width = 420.0f * s;
    const float pad = 22.0f * s;
    const float wrap = width - 2.0f * pad;
    const float bodySize = 17.0f * s;
    const float rowHeight = 23.0f * s;
    const std::string desc = describeCurse(info.desc, tuning_, held.rank);
    const std::string line = "\xE2\x80\x9C" + info.line + "\xE2\x80\x9D";
    std::string next = "Unbroken: nothing raises it further.";
    if (held.rank < kCurseRanks) {
        next = "A second one and " + std::to_string(fuseCost(held.rank + 1, tuning_)) + " Nox make it " + rankName(curseBook_, held.rank + 1) + ".";
    }
    const std::string keys = "Click to put it on " + actionKeyLabels_[static_cast<size_t>(slot.index == 0 ? Action::Curse2 : Action::Curse1)] + " instead.";
    const float descHeight = f.body->CalcTextSizeA(bodySize, 1.0e6f, wrap, desc.c_str()).y;
    const float lineHeight = f.body->CalcTextSizeA(16.0f * s, 1.0e6f, wrap, line.c_str()).y;
    const float tableHead = 26.0f * s;
    const float height = 96.0f * s + descHeight + 14.0f * s + tableHead + rowHeight * static_cast<float>(rows.size()) + 12.0f * s + lineHeight + 10.0f * s +
                         (slot.active ? 42.0f : 21.0f) * s + 16.0f * s;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float margin = 14.0f * s;
    const float lowest = vp->WorkPos.y + vp->WorkSize.y - margin - height;
    const ImVec2 at{std::min(spot.x + 16.0f * s, vp->WorkPos.x + vp->WorkSize.x - margin - width),
                    std::max(vp->WorkPos.y + margin, std::min(spot.y - 48.0f * s, lowest))};
    const float right = at.x + width - pad;
    dl->AddRectFilled(at, {at.x + width, at.y + height}, IM_COL32(9, 7, 8, 235)); // the tree must not show through
    ui::framedPanel(dl, at, {at.x + width, at.y + height}, s, color);
    if (spot.x < at.x) { // it hangs on its row
        dl->AddLine({spot.x - 2.0f * s, spot.y}, {at.x + 2.0f * s, spot.y}, ui::withAlpha(color, 0.8f), 1.6f * s);
        ui::diamond(dl, {at.x, spot.y}, 4.5f * s, color);
    }

    ui::curseStone(dl, hud_, *kind, {at.x + pad + 32.0f * s, at.y + 49.0f * s}, 35.0f * s, held.rank, 1.0f);
    const float left = at.x + pad + 80.0f * s;
    ui::text(dl, f.heading, 21.0f * s, {left, at.y + 19.0f * s}, ui::col::kBone, info.name.c_str());
    ui::text(dl, f.semibold, 17.0f * s, {left, at.y + 45.0f * s}, color, (rankName(curseBook_, held.rank) + (slot.active ? "  \xC2\xB7  active" : "  \xC2\xB7  passive")).c_str());
    std::string state = "Always at work";
    ImU32 stateColor = ui::col::kBoneDim;
    if (slot.active) {
        const bool ready = held.cooldown <= 0.0f;
        state = ready ? "Ready on " + actionKeyLabels_[static_cast<size_t>(slot.index == 0 ? Action::Curse1 : Action::Curse2)]
                      : "Ready in " + std::to_string(static_cast<int>(std::ceil(held.cooldown))) + " s";
        stateColor = ready ? ui::col::kGold : ui::col::kBoneDim;
    }
    ui::text(dl, f.semibold, 16.0f * s, {left, at.y + 65.0f * s}, stateColor, state.c_str());

    float y = at.y + 96.0f * s;
    dl->AddText(f.body, bodySize, {at.x + pad, y}, ui::col::kBone, desc.c_str(), nullptr, wrap);
    y += descHeight + 14.0f * s;

    // Its numbers at every rank, with the rank he has standing out.
    const float cell = 82.0f * s;
    const auto columnX = [&](int rank) { return right - (static_cast<float>(kCurseRanks - rank) + 0.5f) * cell; };
    const int varying = static_cast<int>(std::count_if(rows.begin(), rows.end(), [](const Row& row) { return !row.same; }));
    if (varying > 0) {
        dl->AddRectFilled({columnX(held.rank) - 0.5f * cell, y - 2.0f * s}, {columnX(held.rank) + 0.5f * cell, y + tableHead + rowHeight * static_cast<float>(varying)},
                          ui::withAlpha(color, 0.13f), 3.0f * s);
    }
    for (int rank = 1; rank <= kCurseRanks; ++rank) {
        const bool his = rank == held.rank;
        ui::textCentered(dl, f.semibold, 15.0f * s, columnX(rank), y + 2.0f * s, ui::withAlpha(ui::rankColor(rank), his ? 1.0f : 0.6f), rankName(curseBook_, rank).c_str());
    }
    y += tableHead;
    dl->AddLine({at.x + pad, y - 2.0f * s}, {right, y - 2.0f * s}, ui::withAlpha(ui::col::kBorderDim, 0.7f), s);
    for (const Row& row : rows) {
        ui::text(dl, f.body, 16.0f * s, {at.x + pad, y + 2.0f * s}, ui::col::kBoneDim, row.label.c_str());
        if (row.same) {
            const float w = ui::textSize(f.semibold, 16.0f * s, row.value[0].c_str()).x;
            ui::text(dl, f.semibold, 16.0f * s, {right - w - 6.0f * s, y + 2.0f * s}, ui::col::kBone, row.value[0].c_str());
        } else {
            for (int rank = 1; rank <= kCurseRanks; ++rank) {
                const bool his = rank == held.rank;
                ui::textCentered(dl, his ? f.semibold : f.body, 16.0f * s, columnX(rank), y + 2.0f * s, his ? ui::col::kBone : ui::withAlpha(ui::col::kBoneDim, 0.8f),
                                 row.value[static_cast<size_t>(rank - 1)].c_str());
            }
        }
        y += rowHeight;
    }
    y += 12.0f * s;
    dl->AddText(f.body, 16.0f * s, {at.x + pad, y}, ui::withAlpha(ui::col::kBoneDim, 0.9f), line.c_str(), nullptr, wrap);
    y += lineHeight + 10.0f * s;
    ui::text(dl, f.semibold, 16.0f * s, {at.x + pad, y}, held.rank < kCurseRanks ? ui::rankColor(held.rank + 1) : color, next.c_str());
    if (slot.active) {
        ui::text(dl, f.semibold, 16.0f * s, {at.x + pad, y + 21.0f * s}, ui::col::kGold, keys.c_str());
    }
}

} // namespace nine
