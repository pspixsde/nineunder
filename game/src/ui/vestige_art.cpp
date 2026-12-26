#include "ui/vestige_art.hpp"

#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>

namespace nine::ui {
namespace {

constexpr int kSides = 9;

void outline(ImVec2 (&p)[kSides], ImVec2 c, float r, int seed) {
    for (int i = 0; i < kSides; ++i) {
        const float a = 6.2831853f * (static_cast<float>(i) + 0.35f * (hash01(i, seed) - 0.5f)) / static_cast<float>(kSides);
        const float d = r * (0.93f + 0.09f * hash01(i, seed + 7));
        p[i] = {c.x + std::cos(a) * d, c.y + std::sin(a) * d * 1.06f};
    }
}

} // namespace

ImU32 rankColor(int rank) {
    return rank >= 3 ? IM_COL32(255, 74, 62, 255) : rank == 2 ? IM_COL32(118, 200, 255, 255) : IM_COL32(200, 194, 184, 255);
}

void rune(ImDrawList* dl, const std::vector<std::vector<nu::Vec2>>& strokes, ImVec2 center, float size, ImU32 color, float thickness) {
    for (const std::vector<nu::Vec2>& stroke : strokes) {
        for (const nu::Vec2& p : stroke) {
            dl->PathLineTo({center.x + p.x * size, center.y - p.y * size});
        }
        dl->PathStroke(color, ImDrawFlags_None, thickness);
    }
}

void vestigeStone(ImDrawList* dl, const std::vector<std::vector<nu::Vec2>>& strokes, ImVec2 center, float radius, int rank, float light, int seed) {
    const ImU32 color = rankColor(rank);
    const float lit = std::clamp(light, 0.0f, 1.0f);
    const float flare = std::max(0.0f, light - 1.0f);
    for (int i = 0; i < 10; ++i) { // a soft halo, brighter as it flares
        const float grow = 1.0f + (0.55f + 0.35f * flare) * static_cast<float>(10 - i) / 10.0f;
        dl->AddCircleFilled(center, radius * grow, withAlpha(color, 0.008f + 0.022f * lit + 0.04f * flare), 40);
    }
    ImVec2 p[kSides];
    outline(p, center, radius, seed);
    dl->AddConvexPolyFilled(p, kSides, IM_COL32(13, 11, 13, 252));
    ImVec2 face[kSides]; // its upper side takes the light
    outline(face, {center.x - 0.05f * radius, center.y - 0.09f * radius}, radius * 0.80f, seed + 3);
    dl->AddConvexPolyFilled(face, kSides, IM_COL32(31, 27, 29, 255));
    dl->AddPolyline(p, kSides, withAlpha(lerpColor(IM_COL32(70, 62, 58, 255), color, 0.25f + 0.55f * lit), 0.95f), ImDrawFlags_Closed, std::max(1.0f, radius * 0.06f));
    const ImU32 ink = lerpColor(IM_COL32(92, 86, 84, 255), color, lit);
    if (lit > 0.3f) {
        rune(dl, strokes, center, radius * 0.56f, withAlpha(color, 0.22f * lit), std::max(2.5f, radius * 0.24f));
    }
    rune(dl, strokes, center, radius * 0.56f, ink, std::max(1.2f, radius * 0.085f));
    if (light > 1.0f) {
        rune(dl, strokes, center, radius * 0.56f, withAlpha(IM_COL32_WHITE, light - 1.0f), std::max(1.2f, radius * 0.085f));
    }
}

void vestigeHollow(ImDrawList* dl, ImVec2 center, float radius, int seed, float alpha) {
    ImVec2 p[kSides];
    outline(p, center, radius, seed);
    dl->AddConvexPolyFilled(p, kSides, IM_COL32(8, 6, 7, static_cast<int>(120.0f * alpha)));
    dl->AddPolyline(p, kSides, withAlpha(col::kBorderDim, 0.55f * alpha), ImDrawFlags_Closed, 1.2f);
}

void rankPips(ImDrawList* dl, ImVec2 center, float size, int rank, float alpha) {
    for (int i = 0; i < 3; ++i) {
        const ImVec2 at{center.x + (static_cast<float>(i) - 1.0f) * size * 2.5f, center.y};
        diamond(dl, at, size * 1.25f, IM_COL32(8, 6, 7, static_cast<int>(220.0f * alpha)));
        diamond(dl, at, size, i < rank ? withAlpha(rankColor(rank), alpha) : withAlpha(col::kBorderDim, 0.45f * alpha));
    }
}

} // namespace nine::ui
