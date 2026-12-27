// Vestiges on the screen: the slots of the HUD, the card of the stone at his feet, and the screen where he looks at what he
// carries, makes room for another or uses the great scales.
#include "game_app.hpp"

#include "game_constants.hpp"
#include "ui/hud.hpp"
#include "ui/theme.hpp"
#include "ui/vestige_art.hpp"
#include "nu/core/log.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace nine {
namespace {

/// A tooltip-like panel about one stone. Returns its height; `dl` null: only measures.
float stoneCard(ImDrawList* dl, ImVec2 at, float width, float s, const VestigeBook& book, const Tuning& tuning, Vestige v, int rank, float below) {
    const VestigeInfo& info = book[v];
    ImFont* body = ui::fonts().body;
    ImFont* serif = ui::fonts().serif;
    const float pad = 16.0f * s;
    const float wrap = width - 2.0f * pad;
    const std::string desc = describeVestige(info.desc, tuning, rank);
    const float bodySize = 14.5f * s;
    const float lineSize = 15.0f * s;
    const float descHeight = body->CalcTextSizeA(bodySize, 1.0e6f, wrap, desc.c_str()).y;
    const float lineHeight = serif->CalcTextSizeA(lineSize, 1.0e6f, wrap, info.line.c_str()).y;
    const float height = 72.0f * s + descHeight + 12.0f * s + lineHeight + 12.0f * s + below;
    if (dl == nullptr) {
        return height;
    }
    ui::framedPanel(dl, at, {at.x + width, at.y + height}, s, ui::rankColor(rank));
    ui::vestigeStone(dl, info.rune, {at.x + 38.0f * s, at.y + 36.0f * s}, 22.0f * s, rank, 1.0f, 500 + static_cast<int>(v));
    const float left = at.x + 72.0f * s;
    ui::text(dl, ui::fonts().heading, 18.0f * s, {left, at.y + 13.0f * s}, ui::col::kBone, info.name.c_str());
    const std::string sub = book.ranks[static_cast<size_t>(std::clamp(rank, 1, kVestigeRanks) - 1)] + (isActive(v) ? "  \xC2\xB7  active" : "  \xC2\xB7  passive");
    ui::text(dl, ui::fonts().semibold, 13.0f * s, {left, at.y + 38.0f * s}, ui::rankColor(rank), sub.c_str());
    float y = at.y + 68.0f * s;
    dl->AddText(body, bodySize, {at.x + pad, y}, ui::col::kBone, desc.c_str(), nullptr, wrap);
    y += descHeight + 12.0f * s;
    dl->AddText(serif, lineSize, {at.x + pad, y}, ui::col::kBoneDim, info.line.c_str(), nullptr, wrap);
    return height;
}

[[nodiscard]] float pulse(float time, float speed) {
    return 0.5f + 0.5f * std::sin(time * speed);
}

} // namespace

// --- HUD -------------------------------------------------------------------------------------------

void GameApp::drawVestigeHud() {
    if (skillTreeOpen_ || vestigeScreenOpen()) {
        return;
    }
    const float s = gui();
    const float time = static_cast<float>(ImGui::GetTime());
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const VestigePlay& v = vestigePlay_;
    // On from the abilities (Hud::drawAbilities), to their left; the passive ones in a row over them.
    const float right = vp->WorkPos.x + vp->WorkSize.x - 18.0f * s;
    const float bottom = vp->WorkPos.y + vp->WorkSize.y - 30.0f * s;
    const float beside = right - 351.0f * s;
    constexpr float kRadius = 24.0f;
    constexpr float kSmall = 15.0f;

    const auto lightOf = [&](size_t flash) { return 1.0f + v.flash.at(flash); };
    for (int i = 0; i < kActiveVestiges; ++i) {
        const HeldVestige& held = run_.vestiges.active[static_cast<size_t>(i)];
        const ImVec2 c{beside - (62.0f + 62.0f * static_cast<float>(1 - i)) * s, bottom - 34.0f * s};
        const std::string& key = actionKeyLabels_[static_cast<size_t>(i == 0 ? Action::Vestige1 : Action::Vestige2)];
        const auto kind = vestigeFromId(held.id);
        if (!kind) {
            ui::vestigeHollow(dl, c, kRadius * s, 520 + i, 0.8f);
            ui::keyCap(dl, {c.x, bottom + 3.0f * s}, key.c_str(), 11.0f * s, s, ui::col::kBorderDim, ui::col::kBoneDim, 0.55f);
            continue;
        }
        const bool idle = *kind == Vestige::SunkPan && sunkLoss() < 1.0f; // nothing to weigh yet
        const bool ready = held.cooldown <= 0.0f;
        ui::vestigeStone(dl, vestigeBook_[*kind].rune, c, kRadius * s, held.rank, !ready ? 0.0f : idle ? 0.45f : lightOf(static_cast<size_t>(i)), 520 + i);
        const VestigeTuning& t = tuning_.vestiges;
        const float full = *kind == Vestige::StoppedCount ? t.stoppedCount.cooldown
                           : *kind == Vestige::Undertow   ? t.undertow.cooldown
                           : *kind == Vestige::EmptyHusk  ? t.emptyHusk.cooldown
                                                          : t.sunkPan.cooldown;
        if (!ready) {
            const float done = 1.0f - std::clamp(held.cooldown / std::max(full, 0.001f), 0.0f, 1.0f);
            dl->PathArcTo(c, (kRadius + 4.0f) * s, -1.5707963f, -1.5707963f + 6.2831853f * done, 40);
            dl->PathStroke(ui::withAlpha(ui::rankColor(held.rank), 0.85f), ImDrawFlags_None, 2.4f * s);
            char left[16];
            std::snprintf(left, sizeof(left), held.cooldown >= 1.0f ? "%.0f" : "%.1f", held.cooldown >= 1.0f ? std::ceil(held.cooldown) : held.cooldown);
            const float size = 18.0f * s;
            ui::textCentered(dl, ui::fonts().bold, size, c.x, c.y - 0.5f * size, ui::col::kBone, left, 1.5f);
        } else if (*kind == Vestige::SunkPan && !idle) { // what it would weigh now
            char loss[16];
            std::snprintf(loss, sizeof(loss), "%.0f", sunkLoss());
            ui::textCentered(dl, ui::fonts().bold, 13.0f * s, c.x, c.y - (kRadius + 17.0f) * s, ui::col::kBloodBright, loss, 1.2f);
        }
        ui::rankPips(dl, {c.x, c.y + (kRadius - 1.0f) * s}, 2.6f * s, held.rank);
        ui::keyCap(dl, {c.x, bottom + 3.0f * s}, key.c_str(), 11.0f * s, s, ready ? ui::col::kBronze : ui::col::kBorderDim, ready ? ui::col::kBone : ui::col::kBoneDim);
    }

    const float rowY = bottom - 96.0f * s;
    const int passives = passiveSlots(tuning_);
    for (int i = 0; i < passives; ++i) {
        const HeldVestige& held = run_.vestiges.passive[static_cast<size_t>(i)];
        const ImVec2 c{beside - (124.0f - 42.0f * static_cast<float>(i)) * s, rowY};
        const auto kind = vestigeFromId(held.id);
        if (!kind) {
            ui::vestigeHollow(dl, c, kSmall * s, 530 + i, 0.55f);
            continue;
        }
        // Those that build up show how far they are.
        const VestigeTuning& t = tuning_.vestiges;
        float filled = 1.0f; // of the ring round it
        bool ring = false;
        int count = 0;
        float light = 0.75f;
        switch (*kind) {
        case Vestige::EndlessHunt:
            ring = v.hunt > 0;
            filled = v.huntLeft / std::max(0.01f, t.endlessHunt.seconds);
            count = v.hunt;
            light = v.hunt > 0 ? 1.0f : 0.5f;
            break;
        case Vestige::FifthStroke:
            ring = true;
            filled = static_cast<float>(v.strokes) / static_cast<float>(std::max(1, t.fifthStroke.strokes - 1));
            light = filled >= 1.0f ? 1.2f + 0.2f * pulse(time, 9.0f) : 0.5f; // the next one counts
            break;
        case Vestige::RiversCrust:
            ring = !v.crust;
            filled = v.unhurt / std::max(0.01f, t.riversCrust.seconds(held.rank));
            light = v.crust ? 1.0f : 0.35f;
            break;
        case Vestige::SinnersThirst:
            ring = v.thirst > 0.0f;
            filled = v.thirst / std::max(0.01f, t.sinnersThirst.seconds);
            light = v.thirst > 0.0f ? 1.15f : 0.5f;
            break;
        default:
            break;
        }
        light += v.flash.at(static_cast<size_t>(kActiveVestiges + i));
        ui::vestigeStone(dl, vestigeBook_[*kind].rune, c, kSmall * s, held.rank, light, 530 + i);
        if (ring) {
            dl->PathArcTo(c, (kSmall + 3.0f) * s, -1.5707963f, -1.5707963f + 6.2831853f * std::clamp(filled, 0.0f, 1.0f), 32);
            dl->PathStroke(ui::rankColor(held.rank), ImDrawFlags_None, 2.0f * s);
        }
        if (count > 0) {
            char n[8];
            std::snprintf(n, sizeof(n), "%d", count);
            ui::text(dl, ui::fonts().bold, 12.0f * s, {c.x + 10.0f * s, c.y - 22.0f * s}, ui::col::kBone, n, 1.2f);
        }
        ui::rankPips(dl, {c.x, c.y + (kSmall + 2.0f) * s}, 2.0f * s, held.rank);
    }

    if (v.noteLeft > 0.0f && !v.note.empty()) {
        const float alpha = std::min(1.0f, v.noteLeft / 0.6f);
        const float size = 15.0f * s;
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
        drawVestigePrompt(dl, s);
    }
}

void GameApp::drawVestigePrompt(ImDrawList* dl, float s) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const std::string& key = actionKeyLabels_[static_cast<size_t>(Action::Interact)];
    const float keySize = 13.0f * s;
    const auto option = [&](ImVec2 at, const char* before, const std::string& what, ImU32 color, float held) {
        float x = at.x;
        if (before[0] != '\0') {
            ui::text(dl, ui::fonts().semibold, 13.0f * s, {x, at.y}, ui::col::kBoneDim, before);
            x += ui::textSize(ui::fonts().semibold, 13.0f * s, before).x + 7.0f * s;
        }
        const float w = ui::keyCapWidth(key.c_str(), keySize);
        const ImVec2 cap{x + 0.5f * w, at.y + 8.0f * s};
        ui::keyCap(dl, cap, key.c_str(), keySize, s, ui::col::kGold, ui::col::kBone);
        if (held > 0.0f) {
            dl->PathArcTo(cap, 17.0f * s, -1.5707963f, -1.5707963f + 6.2831853f * held, 32);
            dl->PathStroke(ui::col::kEmber, ImDrawFlags_None, 3.0f * s);
        }
        ui::text(dl, ui::fonts().semibold, 15.0f * s, {x + w + 9.0f * s, at.y - 1.0f * s}, color, what.c_str());
    };

    if (const VestigeDrop* drop = vestigeNear()) {
        const auto kind = vestigeFromId(drop->stone.id);
        if (!kind) {
            return;
        }
        const VestigeDeal deal = vestigeDeal(drop->stone, run_, tuning_);
        const auto rankName = [&](int rank) { return vestigeBook_.ranks[static_cast<size_t>(std::clamp(rank, 1, kVestigeRanks) - 1)]; };
        const std::string cost = std::to_string(deal.cost) + " Nox";
        std::string act;
        std::string why;
        bool can = true;
        switch (deal.offer) {
        case VestigeOffer::Take:
            act = "Take it";
            break;
        case VestigeOffer::Fuse:
            act = "Fuse with yours: " + rankName(deal.rank) + "  (" + cost + ")";
            break;
        case VestigeOffer::FusePoor:
            why = "Fusing it with yours takes " + cost + ", you have " + std::to_string(run_.nox);
            can = false;
            break;
        case VestigeOffer::Trade:
            act = "Swap it for your " + rankName(vestigeRank(*kind)) + " one";
            why = "Fusing the two would take " + cost;
            break;
        case VestigeOffer::Full:
            act = isActive(*kind) ? "No key free: choose what makes room" : "No room: choose what makes room";
            break;
        case VestigeOffer::Whole:
            why = "Yours is Unbroken already";
            can = false;
            break;
        }
        const float width = 344.0f * s;
        const float below = (30.0f + (can ? 27.0f : 0.0f) + (why.empty() ? 0.0f : 22.0f)) * s;
        const float height = stoneCard(nullptr, {}, width, s, vestigeBook_, tuning_, *kind, drop->stone.rank, below);
        const ImVec2 at{std::min(vp->WorkPos.x + 0.60f * vp->WorkSize.x, vp->WorkPos.x + vp->WorkSize.x - width - 18.0f * s),
                        vp->WorkPos.y + 0.42f * vp->WorkSize.y - 0.5f * height};
        stoneCard(dl, at, width, s, vestigeBook_, tuning_, *kind, drop->stone.rank, below);
        float y = at.y + height - below;
        if (!why.empty()) {
            ui::text(dl, ui::fonts().body, 13.5f * s, {at.x + 16.0f * s, y}, can ? ui::col::kBoneDim : ui::col::kBloodBright, why.c_str());
            y += 22.0f * s;
        }
        if (can) {
            option({at.x + 16.0f * s, y}, "", act, deal.offer == VestigeOffer::Fuse ? ui::rankColor(deal.rank) : ui::col::kBone, 0.0f);
            y += 27.0f * s;
        }
        option({at.x + 16.0f * s, y}, "Hold", "Burn it for " + std::to_string(burnWorth(drop->stone.rank, tuning_)) + " Nox", ui::col::kBoneDim,
               std::max(0.0f, vestigePlay_.hold) / std::max(0.01f, tuning_.vestiges.burnSeconds));
        return;
    }
    if (vestigePlay_.atScales) {
        const std::string what = "Weigh a vestige";
        const float width = ui::keyCapWidth(key.c_str(), keySize) + 9.0f * s + ui::textSize(ui::fonts().semibold, 15.0f * s, what.c_str()).x;
        option({vp->WorkPos.x + 0.5f * (vp->WorkSize.x - width), vp->WorkPos.y + 0.70f * vp->WorkSize.y}, "", what, ui::col::kBone, 0.0f);
    }
}

// --- The screen ------------------------------------------------------------------------------------

void GameApp::openVestigeScreen(VestigeScreen screen) {
    if (screen_ != AppScreen::Playing || skillTreeOpen_) {
        return;
    }
    vestigePlay_.screen = screen;
    vestigePlay_.picked.reset();
    vestigePlay_.screenAge = 0.0f;
    vestigePlay_.hold = -1.0f;
    gameplayActive_ = false;
    input().setRelativeMouse(false);
}

void GameApp::closeVestigeScreen() {
    if (!vestigeScreenOpen()) {
        return;
    }
    vestigePlay_.screen = VestigeScreen::Closed;
    if (screen_ == AppScreen::Playing) {
        gameplayActive_ = true;
        input().setRelativeMouse(true);
    }
}

void GameApp::drawVestigeScreen() {
    if (!vestigeScreenOpen()) {
        return;
    }
    VestigePlay& v = vestigePlay_;
    const float s = gui();
    const float time = static_cast<float>(ImGui::GetTime());
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 min = vp->WorkPos;
    const ImVec2 max{min.x + vp->WorkSize.x, min.y + vp->WorkSize.y};
    const float cx = 0.5f * (min.x + max.x);
    v.screenAge += ImGui::GetIO().DeltaTime;

    ImGui::SetNextWindowPos(min, ImGuiCond_Always);
    ImGui::SetNextWindowSize(vp->WorkSize, ImGuiCond_Always);
    ImGui::Begin("##Vestiges", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(min, max, IM_COL32(5, 4, 5, 226));
    ui::softBlot(dl, {cx, min.y + 0.40f * vp->WorkSize.y}, 0.42f * vp->WorkSize.y, 551, IM_COL32(60, 74, 98, 26), 6);

    const VestigeDrop* found = v.screen == VestigeScreen::Choose ? vestigeNear() : nullptr;
    const auto foundKind = found != nullptr ? vestigeFromId(found->stone.id) : std::nullopt;
    if (v.screen == VestigeScreen::Choose && !foundKind) {
        ImGui::End();
        closeVestigeScreen();
        return;
    }
    const int left = weighingsLeft();
    const char* title = v.screen == VestigeScreen::Weigh ? "THE GREAT SCALES" : v.screen == VestigeScreen::Choose ? "MAKE ROOM" : "VESTIGES";
    std::string sub = "What others left unlived. He carries it now.";
    if (v.screen == VestigeScreen::Choose) {
        sub = "Choose what falls at his feet for " + vestigeBook_[*foundKind].name + ".";
    } else if (v.screen == VestigeScreen::Weigh) {
        const bool chained = std::any_of(encounter_.tolls.begin(), encounter_.tolls.end(), [](const TollChain& c) { return c.broken < 0.0f; });
        sub = left > 0  ? "Lay one in: another of the same rank comes back. " + std::to_string(left) + (left == 1 ? " weighing left." : " weighings left.")
              : chained ? "The pans hang still. A broken toll chain would free them once more."
                        : "The pans hang still. They have weighed enough.";
    }
    ui::textCentered(dl, ui::fonts().title, 38.0f * s, cx, min.y + 44.0f * s, ui::col::kBone, title);
    ui::ornamentRule(dl, {cx, min.y + 98.0f * s}, 420.0f * s, ui::col::kBronze, s);
    ui::textCentered(dl, ui::fonts().serif, 18.0f * s, cx, min.y + 110.0f * s, ui::col::kBoneDim, sub.c_str());
    char wallet[32];
    std::snprintf(wallet, sizeof(wallet), "%d Nox", run_.nox);
    hud_.image(dl, ui::Art::Nox, {max.x - 118.0f * s, min.y + 44.0f * s}, {13.0f * s, 13.0f * s});
    ui::text(dl, ui::fonts().bold, 18.0f * s, {max.x - 98.0f * s, min.y + 34.0f * s}, ui::col::kBone, wallet);

    // On the left the slots, two on keys and the rest under them; on the right the one he looks at.
    const float slotsX = cx - 235.0f * s;
    const float cardX = cx + 25.0f * s;
    std::optional<VestigeSlot> hovered;
    std::optional<VestigeSlot> clicked;
    const auto slotAt = [&](VestigeSlot slot, ImVec2 c, float radius) {
        const HeldVestige& held = heldIn(run_.vestiges, slot);
        const auto kind = vestigeFromId(held.id);
        const int seed = (slot.active ? 560 : 570) + slot.index;
        const bool open = kind && (v.screen != VestigeScreen::Choose || slot.active == isActive(*foundKind)) && (v.screen != VestigeScreen::Weigh || left > 0);
        ImGui::SetCursorScreenPos({c.x - radius, c.y - radius});
        ImGui::PushID(seed);
        ImGui::BeginDisabled(!open);
        const bool press = ImGui::InvisibleButton("##slot", {2.0f * radius, 2.0f * radius});
        ImGui::EndDisabled();
        ImGui::PopID();
        const bool over = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
        if (!kind) {
            ui::vestigeHollow(dl, c, radius, seed, 1.0f);
            return;
        }
        if (over) {
            hovered = slot;
        }
        if (press) {
            clicked = slot;
        }
        const bool chosen = v.picked == slot;
        const float back = v.weighedAge < 0.8f && chosen ? 1.0f - v.weighedAge / 0.8f : 0.0f; // fresh out of the pan
        ui::vestigeStone(dl, vestigeBook_[*kind].rune, c, radius * (over && open ? 1.06f : 1.0f), held.rank, open ? (over || chosen ? 1.15f + 0.1f * pulse(time, 4.0f) : 0.85f) + back : v.screen == VestigeScreen::Weigh ? 0.6f : 0.25f, seed);
        if (chosen) {
            dl->AddCircle(c, radius * 1.22f, ui::withAlpha(ui::col::kGold, 0.9f), 48, 2.0f * s);
        }
        if (back > 0.0f) {
            dl->AddCircle(c, radius * (1.0f + 1.4f * (1.0f - back)), ui::withAlpha(ui::rankColor(held.rank), back), 56, 5.0f * back * s);
        }
        ui::rankPips(dl, {c.x, c.y + radius + 11.0f * s}, 4.0f * s, held.rank);
        ui::textCentered(dl, ui::fonts().heading, 13.0f * s, c.x, c.y + radius + 21.0f * s, open ? ui::col::kBone : ui::col::kAsh, vestigeBook_[*kind].name.c_str());
    };
    const float topRow = min.y + 214.0f * s;
    for (int i = 0; i < kActiveVestiges; ++i) {
        const ImVec2 c{slotsX + (static_cast<float>(i) - 0.5f) * 220.0f * s, topRow};
        slotAt({true, i}, c, 44.0f * s);
        ui::keyCap(dl, {c.x - 62.0f * s, c.y}, actionKeyLabels_[static_cast<size_t>(i == 0 ? Action::Vestige1 : Action::Vestige2)].c_str(), 15.0f * s, s,
                   ui::col::kBronze, ui::col::kBone);
    }
    const int passives = passiveSlots(tuning_);
    for (int i = 0; i < passives; ++i) {
        slotAt({false, i}, {slotsX + (static_cast<float>(i % 2) - 0.5f) * 220.0f * s, topRow + (138.0f + 126.0f * static_cast<float>(i / 2)) * s}, 34.0f * s);
    }

    // The one he looks at; over it the one at his feet.
    if (clicked && v.screen != VestigeScreen::Choose) {
        v.picked = clicked;
    }
    if (v.picked && heldIn(run_.vestiges, *v.picked).empty()) {
        v.picked.reset();
    }
    const std::optional<VestigeSlot> shown = hovered ? hovered : v.picked;
    const float cardY = min.y + 150.0f * s;
    const float cardW = 390.0f * s;
    const bool two = foundKind.has_value();
    float under = cardY;
    if (two) {
        ui::text(dl, ui::fonts().heading, 12.0f * s, {cardX, under - 18.0f * s}, ui::col::kGold, "AT HIS FEET");
        under += stoneCard(dl, {cardX, under}, cardW, s, vestigeBook_, tuning_, *foundKind, found->stone.rank, 6.0f * s) + 26.0f * s;
    }
    if (shown) {
        const HeldVestige& held = heldIn(run_.vestiges, *shown);
        const Vestige kind = *vestigeFromId(held.id);
        if (two) {
            ui::text(dl, ui::fonts().heading, 12.0f * s, {cardX, under - 18.0f * s}, ui::col::kGold, "ON HIM");
        }
        under += stoneCard(dl, {cardX, under}, cardW, s, vestigeBook_, tuning_, kind, held.rank, 6.0f * s);
    } else if (!two) {
        const bool any = std::any_of(run_.vestiges.active.begin(), run_.vestiges.active.end(), [](const HeldVestige& h) { return !h.empty(); }) ||
                         std::any_of(run_.vestiges.passive.begin(), run_.vestiges.passive.end(), [](const HeldVestige& h) { return !h.empty(); });
        dl->AddText(ui::fonts().serif, 18.0f * s, {cardX, cardY + 24.0f * s}, ui::col::kBoneDim,
                    any ? "Point at a stone to read it, click it to choose it." : "He carries none yet. They lie in stone bowls, and in what the Brutes have collected.",
                    nullptr, cardW);
    }

    // What he can do with it.
    const auto button = [&](const char* label, int row) {
        const float width = 300.0f * s;
        ImGui::SetCursorScreenPos({cardX + 0.5f * (cardW - width), under + (16.0f + 40.0f * static_cast<float>(row)) * s});
        return ui::menuButton(label, 19.0f * s, width, s, false);
    };
    if (v.screen == VestigeScreen::Choose && clicked) {
        const nu::Vec3 at = found->ground;
        const HeldVestige in = found->stone;
        vestigeNear()->taken = true;
        const HeldVestige out = replaceVestige(in, *clicked, run_);
        dropVestige(out, character().position(), at);
        sounds_.play(Sfx::FinisherHeal);
        flashVestige(*foundKind);
        noteVestige(vestigeBook_[*foundKind].name);
        NU_GAME_INFO("Vestige taken: {} (rank {}) for {}", in.id, in.rank, out.id);
        ImGui::End();
        closeVestigeScreen();
        return;
    }
    if (v.picked && v.screen == VestigeScreen::Look) {
        HeldVestige& held = heldIn(run_.vestiges, *v.picked);
        const std::string burn = "BURN FOR " + std::to_string(burnWorth(held.rank, tuning_)) + " NOX";
        const bool active = v.picked->active;
        if (button("LAY IT DOWN", 0)) {
            dropVestige(std::exchange(held, {}), character().position(), playerFeet() + playerFlatForward() * 1.2f);
        } else if (button(burn.c_str(), 1)) {
            burnVestige(std::exchange(held, {}), playerFeet());
        } else if (active && button("SWAP KEYS", 2)) {
            std::swap(run_.vestiges.active[0], run_.vestiges.active[1]);
            v.picked->index = 1 - v.picked->index;
        }
    } else if (v.picked && v.screen == VestigeScreen::Weigh && left > 0) {
        if (button("LAY IT IN THE PAN", 0)) {
            HeldVestige& held = heldIn(run_.vestiges, *v.picked);
            if (const auto back = weighVestige(vestigeRng_, held, run_.vestiges)) {
                NU_GAME_INFO("Great scales: {} for {} (rank {})", held.id, back->id, back->rank);
                held = *back;
                ++run_.vestiges.weighed;
                v.weighedAge = 0.0f;
                sounds_.play(Sfx::SnareStrain);
                sounds_.play(Sfx::SkillUnlock, 0.7f);
            } else {
                playUiBack(); // he carries every other one of its sort
            }
        }
    }
    v.weighedAge += ImGui::GetIO().DeltaTime; // the game stands still here

    ImGui::SetCursorScreenPos({min.x + 24.0f * s, min.y + 28.0f * s});
    if (ui::menuButton("CLOSE", 20.0f * s, 160.0f * s, s, false)) {
        ImGui::End();
        closeVestigeScreen();
        return;
    }
    ImGui::End();
}

} // namespace nine
