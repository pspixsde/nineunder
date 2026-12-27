#pragma once

// How a curse is drawn on the HUD and in the hub: a lump of dark stone with its sign cut into it, lit in the colour of its
// rank. The pictures are made by assets/source/ui/curses.py.

#include "curses.hpp"

#include <imgui.h>

namespace nine::ui {

class Hud;

/// Faded ash, Restless cold blue, Unbroken crimson. (Nox is violet, Pure Nox gold, his fire orange.)
[[nodiscard]] ImU32 rankColor(int rank);

/// `light` 0 dead .. 1 lit .. 2 flaring.
void curseStone(ImDrawList* dl, const Hud& hud, Curse curse, ImVec2 center, float radius, int rank, float light);
/// Where one could go.
void curseHollow(ImDrawList* dl, const Hud& hud, ImVec2 center, float radius, float alpha);
/// As many diamonds as it has ranks: its rank without its colour.
void rankPips(ImDrawList* dl, ImVec2 center, float size, int rank, float alpha = 1.0f);

} // namespace nine::ui
