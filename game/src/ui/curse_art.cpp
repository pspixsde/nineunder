#include "ui/curse_art.hpp"

#include "ui/hud.hpp"
#include "ui/theme.hpp"

#include <algorithm>

namespace nine::ui {
namespace {

constexpr float kStone = 0.80f; ///< curses.py: how much of its tile a stone fills.

} // namespace

ImU32 rankColor(int rank) {
    return rank >= 3 ? IM_COL32(255, 74, 62, 255) : rank == 2 ? IM_COL32(118, 200, 255, 255) : IM_COL32(200, 194, 184, 255);
}

void curseStone(ImDrawList* dl, const Hud& hud, Curse curse, ImVec2 center, float radius, int rank, float light) {
    const ImU32 color = rankColor(rank);
    const float lit = std::clamp(light, 0.0f, 1.0f);
    const float flare = std::clamp(light - 1.0f, 0.0f, 1.0f);
    const float half = radius / kStone;
    const float halo = radius * (1.75f + 0.45f * flare);
    hud.image(dl, Art::Glow, center, {halo, halo}, withAlpha(color, 0.38f * lit + 0.45f * flare));
    hud.tile(dl, Art::CurseStones, static_cast<int>(curse), center, half);
    hud.tile(dl, Art::CurseSigns, static_cast<int>(curse), center, half, lerpColor(IM_COL32(104, 97, 94, 255), color, lit));
    hud.tile(dl, Art::CurseSigns, static_cast<int>(curse), center, half, withAlpha(IM_COL32_WHITE, 0.75f * flare));
}

void curseHollow(ImDrawList* dl, const Hud& hud, ImVec2 center, float radius, float alpha) {
    hud.tile(dl, Art::CurseStones, static_cast<int>(kCurseCount), center, radius / kStone, withAlpha(IM_COL32_WHITE, alpha));
}

void rankPips(ImDrawList* dl, ImVec2 center, float size, int rank, float alpha) {
    for (int i = 0; i < kCurseRanks; ++i) {
        const ImVec2 at{center.x + (static_cast<float>(i) - 1.0f) * size * 2.5f, center.y};
        diamond(dl, at, size * 1.35f, IM_COL32(8, 6, 7, static_cast<int>(220.0f * alpha)));
        diamond(dl, at, size, i < rank ? withAlpha(rankColor(rank), alpha) : withAlpha(col::kBorderDim, 0.45f * alpha));
    }
}

} // namespace nine::ui
