#pragma once

#include <imgui.h>

namespace nu {
class ImGuiLayer;
}

/// Dark-gothic UI theme: palette, fonts, ImGui style, and draw-list helpers shared by
/// the HUD and menus. All sizes passed to helpers are already multiplied by the GUI scale.
namespace nine::ui {

namespace col {
constexpr ImU32 kVoid = IM_COL32(6, 5, 6, 255);
constexpr ImU32 kPanel = IM_COL32(16, 13, 14, 236);
constexpr ImU32 kPanelHi = IM_COL32(32, 25, 24, 240);
constexpr ImU32 kBorderDim = IM_COL32(92, 72, 56, 220);
constexpr ImU32 kBronze = IM_COL32(196, 146, 86, 255);
constexpr ImU32 kBone = IM_COL32(234, 224, 206, 255);
constexpr ImU32 kBoneDim = IM_COL32(158, 146, 132, 255);
constexpr ImU32 kAsh = IM_COL32(104, 96, 90, 255);
constexpr ImU32 kEmber = IM_COL32(255, 146, 52, 255);
constexpr ImU32 kEmberDeep = IM_COL32(196, 78, 26, 255);
constexpr ImU32 kBlood = IM_COL32(150, 18, 24, 255);
constexpr ImU32 kBloodBright = IM_COL32(222, 46, 40, 255);
constexpr ImU32 kGold = IM_COL32(236, 190, 92, 255);
constexpr ImU32 kInk = IM_COL32(146, 96, 214, 255);
constexpr ImU32 kInkDeep = IM_COL32(64, 30, 104, 255);
} // namespace col

/// Made by assets/source/fonts/make_fonts.py, with capitals and digits in the middle of their line.
struct Fonts {
    ImFont* body = nullptr;     // EB Garamond Medium: whatever has to be read
    ImFont* semibold = nullptr; // EB Garamond, bolder: hints and short lines
    ImFont* bold = nullptr;     // Cinzel Bold: numbers and keys
    ImFont* heading = nullptr;  // Cinzel SemiBold: labels, names
    ImFont* title = nullptr;    // Cinzel Decorative Bold
};

/// Load theme fonts (from data/fonts) and apply the style. Call once after ImGui init.
void initTheme(nu::ImGuiLayer& layer, float scale);
/// Rebuild the ImGui style for a new GUI scale (sizes, paddings, base font size).
void applyStyle(float scale);
[[nodiscard]] const Fonts& fonts();

/// Replace the alpha of a packed colour (alpha in 0..1, multiplied with the existing alpha).
[[nodiscard]] ImU32 withAlpha(ImU32 c, float alpha);
[[nodiscard]] ImU32 lerpColor(ImU32 a, ImU32 b, float t);
/// Fades everything drawn into `dl` since it had `firstVertex` vertices.
void fadeVertices(ImDrawList* dl, int firstVertex, float alpha);

[[nodiscard]] ImVec2 textSize(ImFont* font, float size, const char* text);
/// Text with a soft dark drop shadow for legibility over the 3D scene.
void text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, const char* str, float shadow = 1.0f);
/// Text horizontally centred on `centerX`.
void textCentered(ImDrawList* dl, ImFont* font, float size, float centerX, float y, ImU32 color, const char* str,
                  float shadow = 1.0f);
/// Text with a blurred-looking halo (several offset low-alpha copies).
void glowText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, ImU32 glow, float radius,
              const char* str);

void diamond(ImDrawList* dl, ImVec2 center, float radius, ImU32 color, bool filled = true, float thickness = 1.0f);

// --- Hand-made / hellish primitives -------------------------------------------------------
// Everything below is deterministic per `seed`, so shapes do not swim frame to frame; only a
// slow "breathing" sway (scaled by madness) moves them.

/// Deterministic 0..1 hash for procedural ornament.
[[nodiscard]] float hash01(int i, int salt);

/// HUD madness 0..1: stronger sway on rough shapes and a faint blood double image on text.
/// The HUD sets it while drawing and clears it afterwards, so menus stay steady.
void setMadness(float amount);
[[nodiscard]] float madness();

/// Clockwise outline of min..max with noise-jittered edges, notches and chipped corners.
void roughRectPoints(ImVector<ImVec2>& out, ImVec2 min, ImVec2 max, int seed, float amp, float chip, float step);
/// Rough rectangle: vertical gradient fill (skipped if both alphas are 0) and optional border.
void roughPanel(ImDrawList* dl, ImVec2 min, ImVec2 max, int seed, float amp, float scale, ImU32 fillTop,
                ImU32 fillBottom, ImU32 border = 0, float thickness = 1.0f);
/// Polyline whose segments are subdivided and jittered sideways by up to `amp`.
void roughPolyline(ImDrawList* dl, const ImVec2* points, int count, bool closed, int seed, float amp, float step,
                   ImU32 color, float thickness);
/// Lumpy radial blob (ink, wax, coal); optional droplets around it and an outline.
void inkBlot(ImDrawList* dl, ImVec2 center, float radius, int seed, ImU32 fill, float lumpiness = 0.3f,
             bool droplets = true, ImU32 outline = 0, float thickness = 1.0f);
/// Soft-edged blot: several shrinking ink blots stacked, so it fades out instead of ending hard.
/// `color` alpha is what the centre reaches.
void softBlot(ImDrawList* dl, ImVec2 center, float radius, int seed, ImU32 color, int layers = 4);
/// A few branching hairline cracks running in from the edges of min..max (clipped to it).
void crackLines(ImDrawList* dl, ImVec2 min, ImVec2 max, int seed, int count, ImU32 color, float scale);
/// Diamond with jittered points.
void roughDiamond(ImDrawList* dl, ImVec2 center, float radius, int seed, ImU32 color, bool filled = true,
                  float thickness = 1.0f);

[[nodiscard]] ImVec2 polygonCentroid(const ImVector<ImVec2>& points);
/// Keep the part of convex polygon `in` where dot(p - planePoint, planeNormal) >= 0.
void clipConvex(const ImVector<ImVec2>& in, ImVec2 planePoint, ImVec2 planeNormal, ImVector<ImVec2>& out);
/// Texture mapped onto a convex polygon; UVs come from the rectangle uvRectMin..uvRectMax.
void imagePolygon(ImDrawList* dl, ImTextureRef tex, const ImVector<ImVec2>& points, ImVec2 uvRectMin,
                  ImVec2 uvRectMax, ImU32 tint);

/// Horizontal rule of fading scratch strokes with uneven ends and a rough diamond in the middle.
void ornamentRule(ImDrawList* dl, ImVec2 center, float width, ImU32 color, float scale);
/// Burnt, cracked panel with rough edges, iron corner brackets and nail heads.
void framedPanel(ImDrawList* dl, ImVec2 min, ImVec2 max, float scale, ImU32 accent = col::kBronze);
/// Screen-edge vignette in `color` with alpha `strength` (0..1) at the edges.
void vignette(ImDrawList* dl, ImVec2 min, ImVec2 max, ImU32 color, float strength, float bandFraction = 0.28f);

/// Menu entry drawn as large heading text: diamond markers + ember underline on hover.
/// Uses ImGui item logic for hover/click (keyboard nav included). Returns true when activated.
bool menuButton(const char* label, float fontSize, float width, float scale, bool alignLeft = true);

} // namespace nine::ui
