#pragma once

// How a vestige is drawn on the HUD and its screen: a lump of dark stone with a rune in the colour of its rank.

#include "nu/math/math.hpp"

#include <imgui.h>

#include <vector>

namespace nine::ui {

/// Faded ash, Restless cold blue, Unbroken crimson. (Nox is violet, Pure Nox gold, his fire orange.)
[[nodiscard]] ImU32 rankColor(int rank);

/// Strokes from -1 to 1, y up, `size` pixels to 1.
void rune(ImDrawList* dl, const std::vector<std::vector<nu::Vec2>>& strokes, ImVec2 center, float size, ImU32 color, float thickness);

/// `light` 0 dead .. 1 lit .. 2 flaring. `seed` shapes it.
void vestigeStone(ImDrawList* dl, const std::vector<std::vector<nu::Vec2>>& strokes, ImVec2 center, float radius, int rank, float light, int seed);
/// Where one could go.
void vestigeHollow(ImDrawList* dl, ImVec2 center, float radius, int seed, float alpha);
/// As many diamonds as it has ranks: its rank without its colour.
void rankPips(ImDrawList* dl, ImVec2 center, float size, int rank, float alpha = 1.0f);

} // namespace nine::ui
