#include "ui/theme.hpp"

#include "nu/core/paths.hpp"
#include "nu/ui/imgui_layer.hpp"

#include <algorithm>
#include <cmath>

namespace nine::ui {
namespace {

constexpr float kPi = 3.14159265f;

Fonts g_fonts{};

[[nodiscard]] ImVec4 rgba(int r, int g, int b, float a = 1.0f) {
    return ImVec4{static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f, static_cast<float>(b) / 255.0f, a};
}

[[nodiscard]] float approach(float current, float target, float rate) {
    const float t = 1.0f - std::exp(-rate * ImGui::GetIO().DeltaTime);
    return current + (target - current) * t;
}

float g_madness = 0.0f;

[[nodiscard]] ImVec2 add(ImVec2 a, ImVec2 b) {
    return ImVec2{a.x + b.x, a.y + b.y};
}
[[nodiscard]] ImVec2 sub(ImVec2 a, ImVec2 b) {
    return ImVec2{a.x - b.x, a.y - b.y};
}
[[nodiscard]] ImVec2 mul(ImVec2 a, float k) {
    return ImVec2{a.x * k, a.y * k};
}
[[nodiscard]] float length(ImVec2 a) {
    return std::sqrt(a.x * a.x + a.y * a.y);
}

/// Slow "breathing" sway in about -1..1, scaled up by madness.
[[nodiscard]] float wobble(int i, int seed) {
    const float amount = 0.12f + 0.9f * g_madness;
    const float t = static_cast<float>(ImGui::GetTime());
    return amount * std::sin(t * (1.1f + 0.8f * hash01(i, seed + 91)) + static_cast<float>(i) * 0.9f);
}

/// Signed edge offset for point i (about -1..1): noise, the odd deep notch, plus sway.
[[nodiscard]] float edgeNoise(int i, int seed) {
    float n = 0.65f * (hash01(i, seed) * 2.0f - 1.0f) +
              0.35f * std::sin(static_cast<float>(i) * 1.3f + static_cast<float>(seed));
    if (hash01(i, seed + 17) < 0.06f) {
        n -= 2.2f;
    }
    return n + wobble(i, seed);
}

/// Recolour vertices v0..v1 with a vertical gradient, keeping their alpha (AA fringes stay soft).
void shadeVertical(ImDrawList* dl, int v0, int v1, float y0, float y1, ImU32 top, ImU32 bottom) {
    const float span = std::max(1.0f, y1 - y0);
    for (int v = v0; v < v1; ++v) {
        ImDrawVert& vert = dl->VtxBuffer[v];
        const ImU32 c = lerpColor(top, bottom, (vert.pos.y - y0) / span);
        vert.col = (c & ~IM_COL32_A_MASK) | (vert.col & IM_COL32_A_MASK);
    }
}

} // namespace

void initTheme(nu::ImGuiLayer& layer, float scale) {
    const auto fontPath = [](const char* file) { return nu::Paths::resolveData(std::string("fonts/") + file); };
    g_fonts.body = layer.addFont("body", fontPath("Inter-Regular.ttf"), true);
    g_fonts.semibold = layer.addFont("semibold", fontPath("Inter-SemiBold.ttf"));
    g_fonts.bold = layer.addFont("bold", fontPath("Inter-Bold.ttf"));
    g_fonts.heading = layer.addFont("heading", fontPath("Cinzel-Variable.ttf"));
    g_fonts.title = layer.addFont("title", fontPath("CinzelDecorative-Bold.ttf"));
    g_fonts.serif = layer.addFont("serif", fontPath("EBGaramond-Variable.ttf"));

    // Missing files fall back down the chain so the UI still renders (with the ImGui default last).
    ImFont* fallback = g_fonts.body ? g_fonts.body : ImGui::GetIO().Fonts->AddFontDefault();
    if (!g_fonts.body) {
        g_fonts.body = fallback;
    }
    if (!g_fonts.semibold) {
        g_fonts.semibold = g_fonts.body;
    }
    if (!g_fonts.bold) {
        g_fonts.bold = g_fonts.semibold;
    }
    if (!g_fonts.heading) {
        g_fonts.heading = g_fonts.semibold;
    }
    if (!g_fonts.serif) {
        g_fonts.serif = g_fonts.body;
    }
    if (!g_fonts.title) {
        g_fonts.title = g_fonts.heading;
    }
    applyStyle(scale);
}

const Fonts& fonts() {
    return g_fonts;
}

void applyStyle(float scale) {
    ImGuiStyle st{};
    ImGui::StyleColorsDark(&st);

    st.WindowPadding = ImVec2{18.0f, 16.0f};
    st.FramePadding = ImVec2{10.0f, 6.0f};
    st.ItemSpacing = ImVec2{10.0f, 9.0f};
    st.ItemInnerSpacing = ImVec2{8.0f, 6.0f};
    st.WindowRounding = 2.0f;
    st.ChildRounding = 2.0f;
    st.FrameRounding = 2.0f;
    st.PopupRounding = 2.0f;
    st.GrabRounding = 1.0f;
    st.TabRounding = 2.0f;
    st.ScrollbarRounding = 2.0f;
    st.WindowBorderSize = 1.0f;
    st.FrameBorderSize = 1.0f;
    st.TabBorderSize = 0.0f;
    st.ScrollbarSize = 12.0f;
    st.GrabMinSize = 12.0f;
    st.WindowTitleAlign = ImVec2{0.5f, 0.5f};
    st.ScaleAllSizes(scale);
    st.FontSizeBase = 17.0f;
    st.FontScaleMain = scale;

    ImVec4* c = st.Colors;
    c[ImGuiCol_Text] = rgba(234, 224, 206);
    c[ImGuiCol_TextDisabled] = rgba(140, 128, 116);
    c[ImGuiCol_WindowBg] = rgba(16, 13, 14, 0.94f);
    c[ImGuiCol_ChildBg] = rgba(0, 0, 0, 0.0f);
    c[ImGuiCol_PopupBg] = rgba(18, 14, 14, 0.97f);
    c[ImGuiCol_Border] = rgba(110, 84, 62, 0.75f);
    c[ImGuiCol_BorderShadow] = rgba(0, 0, 0, 0.0f);
    c[ImGuiCol_FrameBg] = rgba(28, 22, 21, 1.0f);
    c[ImGuiCol_FrameBgHovered] = rgba(48, 32, 26, 1.0f);
    c[ImGuiCol_FrameBgActive] = rgba(64, 38, 24, 1.0f);
    c[ImGuiCol_TitleBg] = rgba(20, 14, 13, 1.0f);
    c[ImGuiCol_TitleBgActive] = rgba(40, 22, 16, 1.0f);
    c[ImGuiCol_TitleBgCollapsed] = rgba(20, 14, 13, 0.8f);
    c[ImGuiCol_ScrollbarBg] = rgba(10, 8, 8, 0.6f);
    c[ImGuiCol_ScrollbarGrab] = rgba(80, 60, 46, 1.0f);
    c[ImGuiCol_ScrollbarGrabHovered] = rgba(120, 82, 54, 1.0f);
    c[ImGuiCol_ScrollbarGrabActive] = rgba(196, 120, 60, 1.0f);
    c[ImGuiCol_CheckMark] = rgba(255, 146, 52);
    c[ImGuiCol_CheckboxSelectedBg] = rgba(48, 30, 22, 1.0f);
    c[ImGuiCol_NavCursor] = rgba(255, 146, 52, 0.8f);
    c[ImGuiCol_SliderGrab] = rgba(214, 112, 40);
    c[ImGuiCol_SliderGrabActive] = rgba(255, 160, 72);
    c[ImGuiCol_Button] = rgba(40, 28, 25, 1.0f);
    c[ImGuiCol_ButtonHovered] = rgba(96, 46, 24, 1.0f);
    c[ImGuiCol_ButtonActive] = rgba(150, 66, 24, 1.0f);
    c[ImGuiCol_Header] = rgba(60, 34, 24, 1.0f);
    c[ImGuiCol_HeaderHovered] = rgba(96, 46, 24, 1.0f);
    c[ImGuiCol_HeaderActive] = rgba(150, 66, 24, 1.0f);
    c[ImGuiCol_Separator] = rgba(110, 84, 62, 0.6f);
    c[ImGuiCol_SeparatorHovered] = rgba(196, 120, 60, 0.8f);
    c[ImGuiCol_SeparatorActive] = rgba(255, 146, 52, 1.0f);
    c[ImGuiCol_ResizeGrip] = rgba(110, 84, 62, 0.3f);
    c[ImGuiCol_ResizeGripHovered] = rgba(196, 120, 60, 0.7f);
    c[ImGuiCol_ResizeGripActive] = rgba(255, 146, 52, 0.9f);
    c[ImGuiCol_Tab] = rgba(28, 21, 20, 1.0f);
    c[ImGuiCol_TabHovered] = rgba(96, 46, 24, 1.0f);
    c[ImGuiCol_TabSelected] = rgba(66, 36, 22, 1.0f);
    c[ImGuiCol_TabSelectedOverline] = rgba(255, 146, 52, 1.0f);
    c[ImGuiCol_TabDimmed] = rgba(22, 17, 16, 1.0f);
    c[ImGuiCol_TabDimmedSelected] = rgba(44, 28, 20, 1.0f);
    c[ImGuiCol_TextSelectedBg] = rgba(196, 96, 40, 0.45f);
    c[ImGuiCol_ModalWindowDimBg] = rgba(0, 0, 0, 0.6f);

    ImGui::GetStyle() = st;
}

ImU32 withAlpha(ImU32 c, float alpha) {
    const float a = static_cast<float>((c >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(alpha, 0.0f, 1.0f);
    return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a + 0.5f) << IM_COL32_A_SHIFT);
}

ImU32 lerpColor(ImU32 a, ImU32 b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    const auto ch = [&](int shift) {
        const float va = static_cast<float>((a >> shift) & 0xFF);
        const float vb = static_cast<float>((b >> shift) & 0xFF);
        return static_cast<ImU32>(va + (vb - va) * t + 0.5f) << shift;
    };
    return ch(IM_COL32_R_SHIFT) | ch(IM_COL32_G_SHIFT) | ch(IM_COL32_B_SHIFT) | ch(IM_COL32_A_SHIFT);
}

ImVec2 textSize(ImFont* font, float size, const char* str) {
    return font->CalcTextSizeA(size, 100000.0f, 0.0f, str);
}

void text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, const char* str, float shadow) {
    if (g_madness > 0.25f) {
        // Dread: a faint blood-red double image that drifts off the text.
        const float m = (g_madness - 0.25f) / 0.75f;
        const float t = static_cast<float>(ImGui::GetTime());
        const float a = static_cast<float>((color >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
        const ImVec2 off{std::sin(t * 7.3f + pos.y * 0.05f) * (1.0f + 2.5f * m),
                         std::cos(t * 5.1f + pos.x * 0.05f) * (0.5f + 1.5f * m)};
        dl->AddText(font, size, ImVec2{pos.x + off.x, pos.y + off.y}, withAlpha(col::kBloodBright, (0.18f + 0.3f * m) * a),
                    str);
    }
    if (shadow > 0.0f) {
        const float off = std::clamp(size * 0.035f, 1.0f, 2.5f) * shadow;
        const ImU32 shade = withAlpha(IM_COL32(0, 0, 0, 170), static_cast<float>((color >> IM_COL32_A_SHIFT) & 0xFF) /
                                                                  255.0f);
        dl->AddText(font, size, ImVec2{pos.x + off, pos.y + off}, shade, str);
    }
    dl->AddText(font, size, pos, color, str);
}

void textCentered(ImDrawList* dl, ImFont* font, float size, float centerX, float y, ImU32 color, const char* str,
                  float shadow) {
    const ImVec2 sz = textSize(font, size, str);
    text(dl, font, size, ImVec2{centerX - sz.x * 0.5f, y}, color, str, shadow);
}

void glowText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 color, ImU32 glow, float radius,
              const char* str) {
    // Many faint taps on several rings approximate a soft halo without visible "ghost" copies.
    constexpr int kTaps = 16;
    constexpr int kRings = 4;
    for (int ring = kRings; ring >= 1; --ring) {
        const float r = radius * static_cast<float>(ring) / static_cast<float>(kRings);
        const ImU32 tap = withAlpha(glow, 0.022f + 0.012f * static_cast<float>(kRings - ring));
        const float twist = static_cast<float>(ring) * 0.37f;
        for (int i = 0; i < kTaps; ++i) {
            const float a = static_cast<float>(i) / static_cast<float>(kTaps) * 2.0f * kPi + twist;
            dl->AddText(font, size, ImVec2{pos.x + std::cos(a) * r, pos.y + std::sin(a) * r}, tap, str);
        }
    }
    text(dl, font, size, pos, color, str, 1.0f);
}

void diamond(ImDrawList* dl, ImVec2 c, float r, ImU32 color, bool filled, float thickness) {
    const ImVec2 p[4] = {{c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y}};
    if (filled) {
        dl->AddConvexPolyFilled(p, 4, color);
    } else {
        dl->AddPolyline(p, 4, color, ImDrawFlags_Closed, thickness);
    }
}

float hash01(int i, int salt) {
    unsigned int x = static_cast<unsigned int>(i) * 747796405u + static_cast<unsigned int>(salt) * 2891336453u;
    x = ((x >> ((x >> 28u) + 4u)) ^ x) * 277803737u;
    x = (x >> 22u) ^ x;
    return static_cast<float>(x & 0xFFFFu) / 65535.0f;
}

void setMadness(float amount) {
    g_madness = std::clamp(amount, 0.0f, 1.0f);
}

float madness() {
    return g_madness;
}

void roughRectPoints(ImVector<ImVec2>& out, ImVec2 min, ImVec2 max, int seed, float amp, float chip, float step) {
    out.resize(0);
    const ImVec2 corners[4] = {min, {max.x, min.y}, max, {min.x, max.y}};
    float chips[4];
    for (int k = 0; k < 4; ++k) {
        chips[k] = hash01(k, seed + 3) < 0.55f ? chip * (0.4f + 0.6f * hash01(k, seed + 4)) : 0.0f;
    }
    step = std::max(step, 2.0f);
    int idx = 0;
    for (int e = 0; e < 4; ++e) {
        const ImVec2 a = corners[e];
        const ImVec2 b = corners[(e + 1) % 4];
        const ImVec2 d = sub(b, a);
        const float len = length(d);
        if (len < 1.0e-3f) {
            continue;
        }
        const ImVec2 dir = mul(d, 1.0f / len);
        const ImVec2 n{dir.y, -dir.x}; // outward for this clockwise winding
        const float cs = std::min(chips[e], len * 0.3f);
        const float ce = std::min(chips[(e + 1) % 4], len * 0.3f);
        out.push_back(add(a, mul(dir, cs)));
        const int segs = std::max(2, static_cast<int>(len / step));
        for (int i = 1; i < segs; ++i) {
            const float dist = len * static_cast<float>(i) / static_cast<float>(segs);
            if (dist <= cs + step * 0.4f || dist >= len - ce - step * 0.4f) {
                continue;
            }
            out.push_back(add(add(a, mul(dir, dist)), mul(n, amp * edgeNoise(idx++, seed))));
        }
        if (ce > 0.0f) {
            out.push_back(sub(b, mul(dir, ce)));
        }
    }
}

void roughPanel(ImDrawList* dl, ImVec2 min, ImVec2 max, int seed, float amp, float scale, ImU32 fillTop,
                ImU32 fillBottom, ImU32 border, float thickness) {
    static ImVector<ImVec2> pts;
    roughRectPoints(pts, min, max, seed, amp, amp * 3.5f, 7.0f * scale);
    if (pts.Size < 3) {
        return;
    }
    if (((fillTop | fillBottom) & IM_COL32_A_MASK) != 0) {
        const int v0 = dl->VtxBuffer.Size;
        dl->AddConcavePolyFilled(pts.Data, pts.Size, fillTop);
        if (fillTop != fillBottom) {
            shadeVertical(dl, v0, dl->VtxBuffer.Size, min.y, max.y, fillTop, fillBottom);
        }
    }
    if ((border & IM_COL32_A_MASK) != 0) {
        dl->AddPolyline(pts.Data, pts.Size, border, ImDrawFlags_Closed, thickness);
    }
}

void roughPolyline(ImDrawList* dl, const ImVec2* points, int count, bool closed, int seed, float amp, float step,
                   ImU32 color, float thickness) {
    if (count < 2) {
        return;
    }
    static ImVector<ImVec2> out;
    out.resize(0);
    step = std::max(step, 2.0f);
    int idx = 0;
    const int edges = closed ? count : count - 1;
    for (int e = 0; e < edges; ++e) {
        const ImVec2 a = points[e];
        const ImVec2 b = points[(e + 1) % count];
        const ImVec2 d = sub(b, a);
        const float len = length(d);
        out.push_back(a);
        if (len < 1.0e-3f) {
            continue;
        }
        const ImVec2 dir = mul(d, 1.0f / len);
        const ImVec2 n{dir.y, -dir.x};
        const int segs = std::max(1, static_cast<int>(len / step));
        for (int i = 1; i < segs; ++i) {
            const float dist = len * static_cast<float>(i) / static_cast<float>(segs);
            out.push_back(add(add(a, mul(dir, dist)), mul(n, amp * edgeNoise(idx++, seed))));
        }
    }
    if (!closed) {
        out.push_back(points[count - 1]);
    }
    dl->AddPolyline(out.Data, out.Size, color, closed ? ImDrawFlags_Closed : ImDrawFlags_None, thickness);
}

void inkBlot(ImDrawList* dl, ImVec2 center, float radius, int seed, ImU32 fill, float lumpiness, bool droplets,
             ImU32 outline, float thickness) {
    constexpr int kPoints = 20;
    ImVec2 pts[kPoints];
    for (int i = 0; i < kPoints; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(kPoints) * 2.0f * kPi;
        const float k = 1.0f +
                        lumpiness * (0.7f * (hash01(i, seed) * 2.0f - 1.0f) +
                                     0.3f * std::sin(a * 3.0f + static_cast<float>(seed))) +
                        lumpiness * 0.5f * wobble(i, seed);
        pts[i] = ImVec2{center.x + std::cos(a) * radius * k, center.y + std::sin(a) * radius * k};
    }
    if ((fill & IM_COL32_A_MASK) != 0) {
        dl->AddConcavePolyFilled(pts, kPoints, fill);
        if (droplets) {
            for (int d = 0; d < 3; ++d) {
                if (hash01(d, seed + 50) > 0.7f) {
                    continue;
                }
                const float a = hash01(d, seed + 51) * 2.0f * kPi;
                const float dist = radius * (1.2f + 0.4f * hash01(d, seed + 52));
                const float r = radius * (0.07f + 0.1f * hash01(d, seed + 53));
                dl->AddCircleFilled(ImVec2{center.x + std::cos(a) * dist, center.y + std::sin(a) * dist}, r, fill, 10);
            }
        }
    }
    if ((outline & IM_COL32_A_MASK) != 0) {
        dl->AddPolyline(pts, kPoints, outline, ImDrawFlags_Closed, thickness);
    }
}

void softBlot(ImDrawList* dl, ImVec2 center, float radius, int seed, ImU32 color, int layers) {
    layers = std::max(1, layers);
    const float each = 1.0f / static_cast<float>(layers);
    for (int l = 0; l < layers; ++l) {
        const float r = radius * (1.0f - 0.6f * static_cast<float>(l) / static_cast<float>(layers));
        inkBlot(dl, center, r, seed + l, withAlpha(color, each), 0.25f, false);
    }
}

void softShade(ImDrawList* dl, ImVec2 center, ImVec2 radii, ImU32 color) {
    constexpr int kRings = 8;
    constexpr int kSides = 48;
    const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    dl->PrimReserve(kRings * kSides * 6, (kRings + 1) * (kSides + 1));
    const auto first = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
    for (int r = 0; r <= kRings; ++r) {
        const float t = static_cast<float>(r) / static_cast<float>(kRings);
        const float fade = 1.0f - t * t * (3.0f - 2.0f * t);
        for (int i = 0; i <= kSides; ++i) {
            const float a = static_cast<float>(i) / static_cast<float>(kSides) * 2.0f * kPi;
            dl->PrimWriteVtx(ImVec2{center.x + std::cos(a) * radii.x * t, center.y + std::sin(a) * radii.y * t}, uv,
                             withAlpha(color, fade));
        }
    }
    for (int r = 0; r < kRings; ++r) {
        for (int i = 0; i < kSides; ++i) {
            const int a = first + r * (kSides + 1) + i;
            const int b = a + kSides + 1;
            for (const int v : {a, b, b + 1, a, b + 1, a + 1}) {
                dl->PrimWriteIdx(static_cast<ImDrawIdx>(v));
            }
        }
    }
}

void crackLines(ImDrawList* dl, ImVec2 min, ImVec2 max, int seed, int count, ImU32 color, float scale) {
    dl->PushClipRect(min, max, true);
    const float t = std::max(1.0f, 0.9f * scale);
    for (int c = 0; c < count; ++c) {
        const int s = seed * 13 + c * 101;
        const int edge = static_cast<int>(hash01(c, s) * 4.0f) % 4;
        const float u = 0.15f + 0.7f * hash01(c, s + 1);
        ImVec2 p{};
        float ang = 0.0f;
        switch (edge) {
        case 0:
            p = ImVec2{min.x + (max.x - min.x) * u, min.y};
            ang = kPi * 0.5f;
            break;
        case 1:
            p = ImVec2{max.x, min.y + (max.y - min.y) * u};
            ang = kPi;
            break;
        case 2:
            p = ImVec2{min.x + (max.x - min.x) * u, max.y};
            ang = -kPi * 0.5f;
            break;
        default:
            p = ImVec2{min.x, min.y + (max.y - min.y) * u};
            ang = 0.0f;
            break;
        }
        ang += (hash01(c, s + 2) - 0.5f) * 1.2f;
        ImVec2 path[8];
        int n = 0;
        path[n++] = p;
        const int segs = 4 + static_cast<int>(hash01(c, s + 3) * 3.99f); // 4..7
        ImVec2 branchFrom = p;
        float branchAng = ang;
        for (int i = 0; i < segs; ++i) {
            ang += (hash01(i, s + 4) - 0.5f) * 1.0f;
            const float len = (5.0f + 8.0f * hash01(i, s + 5)) * scale;
            p = ImVec2{p.x + std::cos(ang) * len, p.y + std::sin(ang) * len};
            path[n++] = p;
            if (i == segs / 2) {
                branchFrom = p;
                branchAng = ang + (hash01(c, s + 6) < 0.5f ? 0.7f : -0.7f);
            }
        }
        dl->AddPolyline(path, n, color, ImDrawFlags_None, t);
        ImVec2 branch[4];
        branch[0] = branchFrom;
        for (int i = 1; i < 4; ++i) {
            branchAng += (hash01(i, s + 7) - 0.5f) * 0.8f;
            const float len = (4.0f + 4.0f * hash01(i, s + 8)) * scale;
            branch[i] = ImVec2{branch[i - 1].x + std::cos(branchAng) * len, branch[i - 1].y + std::sin(branchAng) * len};
        }
        dl->AddPolyline(branch, 4, withAlpha(color, 0.7f), ImDrawFlags_None, std::max(1.0f, t * 0.7f));
    }
    dl->PopClipRect();
}

void roughDiamond(ImDrawList* dl, ImVec2 center, float radius, int seed, ImU32 color, bool filled, float thickness) {
    const ImVec2 dirs[4] = {{0.0f, -1.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}, {-1.0f, 0.0f}};
    ImVec2 p[4];
    for (int k = 0; k < 4; ++k) {
        const float j = 1.0f + 0.22f * (hash01(k, seed) * 2.0f - 1.0f) + 0.1f * wobble(k, seed);
        const float side = 0.12f * radius * (hash01(k, seed + 1) - 0.5f);
        p[k] = ImVec2{center.x + dirs[k].x * radius * j - dirs[k].y * side,
                      center.y + dirs[k].y * radius * j + dirs[k].x * side};
    }
    if (filled) {
        dl->AddConvexPolyFilled(p, 4, color);
    } else {
        dl->AddPolyline(p, 4, color, ImDrawFlags_Closed, thickness);
    }
}

void shardPoints(ImVector<ImVec2>& out, ImVec2 min, ImVec2 max, int seed) {
    out.resize(0);
    const float w = max.x - min.x;
    const float h = max.y - min.y;
    const ImVec2 base[4] = {min, {max.x, min.y}, max, {min.x, max.y}};
    const float sx[4] = {1.0f, -1.0f, -1.0f, 1.0f};
    const float sy[4] = {1.0f, 1.0f, -1.0f, -1.0f};
    ImVec2 c[4];
    for (int k = 0; k < 4; ++k) {
        c[k] = ImVec2{base[k].x + sx[k] * w * (0.01f + 0.09f * hash01(k, seed + 1)),
                      base[k].y + sy[k] * h * (0.01f + 0.09f * hash01(k, seed + 2))};
    }
    for (int k = 0; k < 4; ++k) {
        if (hash01(k, seed + 3) < 0.45f) {
            const float cs = std::min(w, h) * (0.08f + 0.1f * hash01(k, seed + 4));
            const ImVec2 toPrev = sub(c[(k + 3) % 4], c[k]);
            const ImVec2 toNext = sub(c[(k + 1) % 4], c[k]);
            out.push_back(add(c[k], mul(toPrev, cs / std::max(1.0f, length(toPrev)))));
            out.push_back(add(c[k], mul(toNext, cs / std::max(1.0f, length(toNext)))));
        } else {
            out.push_back(c[k]);
        }
    }
}

ImVec2 polygonCentroid(const ImVector<ImVec2>& points) {
    ImVec2 c{0.0f, 0.0f};
    for (const ImVec2& p : points) {
        c = add(c, p);
    }
    return points.Size > 0 ? mul(c, 1.0f / static_cast<float>(points.Size)) : c;
}

void scalePolygon(const ImVector<ImVec2>& in, ImVec2 center, float k, ImVector<ImVec2>& out) {
    out.resize(0);
    for (const ImVec2& p : in) {
        out.push_back(add(center, mul(sub(p, center), k)));
    }
}

void clipConvex(const ImVector<ImVec2>& in, ImVec2 planePoint, ImVec2 planeNormal, ImVector<ImVec2>& out) {
    out.resize(0);
    const int count = in.Size;
    for (int i = 0; i < count; ++i) {
        const ImVec2 a = in[i];
        const ImVec2 b = in[(i + 1) % count];
        const float da = (a.x - planePoint.x) * planeNormal.x + (a.y - planePoint.y) * planeNormal.y;
        const float db = (b.x - planePoint.x) * planeNormal.x + (b.y - planePoint.y) * planeNormal.y;
        if (da >= 0.0f) {
            out.push_back(a);
        }
        if ((da >= 0.0f) != (db >= 0.0f)) {
            out.push_back(add(a, mul(sub(b, a), da / (da - db))));
        }
    }
}

void imagePolygon(ImDrawList* dl, ImTextureRef tex, const ImVector<ImVec2>& points, ImVec2 uvRectMin,
                  ImVec2 uvRectMax, ImU32 tint) {
    const int n = points.Size;
    if (n < 3) {
        return;
    }
    const float iw = 1.0f / std::max(1.0f, uvRectMax.x - uvRectMin.x);
    const float ih = 1.0f / std::max(1.0f, uvRectMax.y - uvRectMin.y);
    const auto uv = [&](ImVec2 p) { return ImVec2{(p.x - uvRectMin.x) * iw, (p.y - uvRectMin.y) * ih}; };
    const ImVec2 c = polygonCentroid(points);
    // Triangle fan from the centroid: exact for convex shapes.
    dl->PushTexture(tex);
    dl->PrimReserve(n * 3, n + 1);
    const unsigned int base = dl->_VtxCurrentIdx;
    dl->PrimWriteVtx(c, uv(c), tint);
    for (const ImVec2& p : points) {
        dl->PrimWriteVtx(p, uv(p), tint);
    }
    for (int i = 0; i < n; ++i) {
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(base));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + 1 + static_cast<unsigned int>(i)));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + 1 + static_cast<unsigned int>((i + 1) % n)));
    }
    dl->PopTexture();
}

void radialCooldown(ImDrawList* dl, const ImVector<ImVec2>& polygon, ImVec2 center, float pct, ImU32 color) {
    pct = std::clamp(pct, 0.0f, 1.0f);
    if (pct <= 0.0f || polygon.Size < 3) {
        return;
    }
    static ImVector<ImVec2> a;
    static ImVector<ImVec2> b;
    // Remaining time is the clockwise wedge that ends at 12 o'clock; it shrinks as the cooldown runs.
    const float end = -kPi * 0.5f + 2.0f * kPi;
    float s = end - pct * 2.0f * kPi;
    while (s < end - 1.0e-4f) {
        const float e = std::min(end, s + kPi * 0.5f); // each wedge = intersection of two half-planes
        clipConvex(polygon, center, ImVec2{-std::sin(s), std::cos(s)}, a);
        clipConvex(a, center, ImVec2{std::sin(e), -std::cos(e)}, b);
        if (b.Size >= 3) {
            dl->AddConvexPolyFilled(b.Data, b.Size, color);
        }
        s = e;
    }
}

void ornamentRule(ImDrawList* dl, ImVec2 center, float width, ImU32 color, float scale) {
    const int seed = static_cast<int>(width);
    const float half = width * 0.5f;
    const float gap = 9.0f * scale;
    constexpr int kSegs = 9;
    for (int side = 0; side < 2; ++side) {
        const float dir = side == 0 ? -1.0f : 1.0f;
        for (int stroke = 0; stroke < 2; ++stroke) {
            const int s = seed + side * 7 + stroke * 3;
            const bool main = stroke == 0;
            const float start = gap + (main ? 0.0f : 6.0f * scale * hash01(2, s));
            const float reach =
                std::max(start + 4.0f, half * (main ? 0.8f + 0.2f * hash01(0, s) : 0.35f + 0.35f * hash01(1, s)));
            const float yOff = main ? 0.0f : (hash01(3, s) < 0.5f ? -1.0f : 1.0f) * (1.4f + hash01(4, s)) * scale;
            const float thick = std::max(1.0f, scale * (main ? 1.1f : 0.75f));
            ImVec2 prev{center.x + dir * start, center.y + yOff};
            for (int j = 1; j <= kSegs; ++j) {
                const float u = static_cast<float>(j) / static_cast<float>(kSegs);
                const ImVec2 p{center.x + dir * (start + (reach - start) * u),
                               center.y + yOff + (hash01(j, s + 9) - 0.5f) * 1.1f * scale};
                const float fade = std::pow(1.0f - (u - 0.5f / kSegs), 0.8f) * (main ? 1.0f : 0.55f);
                dl->AddLine(prev, p, withAlpha(color, fade), thick);
                prev = p;
            }
        }
    }
    roughDiamond(dl, center, 4.2f * scale, seed, color, false, std::max(1.0f, 1.2f * scale));
    roughDiamond(dl, center, 1.9f * scale, seed + 1, color, true);
}

void framedPanel(ImDrawList* dl, ImVec2 min, ImVec2 max, float scale, ImU32 accent) {
    const int seed = static_cast<int>(max.x - min.x) * 31 + static_cast<int>(max.y - min.y);
    roughPanel(dl, min, max, seed, 2.2f * scale, scale, col::kPanelHi, col::kPanel);

    // Scorch: dark blotches along the inner edges, and grime pooling at the bottom.
    dl->PushClipRect(min, max, true);
    for (int k = 0; k < 6; ++k) {
        const float u = 0.1f + 0.8f * hash01(k, seed + 20);
        const float r = (16.0f + 22.0f * hash01(k, seed + 21)) * scale;
        const float in = r * 0.35f;
        ImVec2 c{};
        switch (k % 4) {
        case 0:
            c = ImVec2{min.x + (max.x - min.x) * u, min.y + in};
            break;
        case 1:
            c = ImVec2{max.x - in, min.y + (max.y - min.y) * u};
            break;
        case 2:
            c = ImVec2{min.x + (max.x - min.x) * u, max.y - in};
            break;
        default:
            c = ImVec2{min.x + in, min.y + (max.y - min.y) * u};
            break;
        }
        softBlot(dl, c, r, seed + 30 + k * 5, IM_COL32(0, 0, 0, 110));
    }
    const float grimeTop = max.y - (max.y - min.y) * 0.3f;
    dl->AddRectFilledMultiColor(ImVec2{min.x, grimeTop}, max, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                                IM_COL32(8, 2, 2, 90), IM_COL32(8, 2, 2, 90));
    dl->PopClipRect();
    crackLines(dl, min, max, seed + 5, 3, IM_COL32(0, 0, 0, 160), scale);

    roughPanel(dl, min, max, seed, 2.2f * scale, scale, 0, 0, col::kBorderDim, std::max(1.0f, 1.3f * scale));
    const float inset = 6.0f * scale;
    roughPanel(dl, ImVec2{min.x + inset, min.y + inset}, ImVec2{max.x - inset, max.y - inset}, seed + 2, 1.0f * scale,
               scale, 0, 0, withAlpha(accent, 0.24f), 1.0f);

    // Iron corner brackets with nail heads.
    const ImVec2 corners[4] = {min, {max.x, min.y}, max, {min.x, max.y}};
    const float sx[4] = {1.0f, -1.0f, -1.0f, 1.0f};
    const float sy[4] = {1.0f, 1.0f, -1.0f, -1.0f};
    for (int i = 0; i < 4; ++i) {
        // Inset so the iron reads as its own piece instead of merging into the border.
        const ImVec2 c{corners[i].x + sx[i] * 4.0f * scale, corners[i].y + sy[i] * 4.0f * scale};
        const float lenX = (14.0f + 10.0f * hash01(i, seed + 60)) * scale;
        const float lenY = (14.0f + 10.0f * hash01(i, seed + 61)) * scale;
        const ImVec2 bracket[3] = {{c.x + sx[i] * lenX, c.y}, c, {c.x, c.y + sy[i] * lenY}};
        roughPolyline(dl, bracket, 3, false, seed + 70 + i, 0.7f * scale, 5.0f * scale, IM_COL32(22, 17, 16, 255),
                      std::max(2.0f, 3.4f * scale));
        roughPolyline(dl, bracket, 3, false, seed + 70 + i, 0.7f * scale, 5.0f * scale, accent,
                      std::max(1.5f, 1.6f * scale));
        const ImVec2 nail{c.x + sx[i] * 6.0f * scale, c.y + sy[i] * 6.0f * scale};
        dl->AddCircleFilled(nail, 2.6f * scale, IM_COL32(18, 14, 13, 255), 10);
        dl->AddCircleFilled(nail, 1.5f * scale, withAlpha(accent, 0.8f), 8);
    }
    const float midX = (min.x + max.x) * 0.5f;
    roughDiamond(dl, ImVec2{midX, min.y}, 4.5f * scale, seed + 80, accent);
    roughDiamond(dl, ImVec2{midX, max.y}, 4.5f * scale, seed + 81, accent);
}

void tornBar(ImDrawList* dl, ImVec2 min, ImVec2 max, float pct, float chipPct, ImU32 fillTop, ImU32 fillBottom,
             ImU32 border, float scale, int seed, float drip) {
    pct = std::clamp(pct, 0.0f, 1.0f);
    chipPct = std::clamp(chipPct, pct, 1.0f);
    const float w = max.x - min.x;
    const float h = max.y - min.y;
    const float pad = 2.5f * scale;
    const ImVec2 fMin{min.x - pad, min.y - pad};
    const ImVec2 fMax{max.x + pad, max.y + pad};
    static ImVector<ImVec2> poly;

    roughPanel(dl, fMin, fMax, seed, 0.9f * scale, scale, IM_COL32(8, 6, 7, 230), IM_COL32(16, 8, 8, 230));

    // Torn vertical edge at x, top to bottom; teeth bite back toward `floorX`.
    const auto tornEdge = [&](float x, float depth, int s, float floorX) {
        constexpr int kTeeth = 5;
        for (int i = 0; i <= kTeeth; ++i) {
            const float y = min.y + h * static_cast<float>(i) / static_cast<float>(kTeeth);
            const float bite = (i == 0 || i == kTeeth) ? 0.0f : depth * hash01(i, s);
            poly.push_back(ImVec2{std::max(floorX, x - bite), y});
        }
    };

    if (chipPct > pct) {
        poly.resize(0);
        const float x0 = min.x + w * pct;
        const float x1 = min.x + w * chipPct;
        poly.push_back(ImVec2{x0, min.y});
        tornEdge(x1, h * 0.6f, seed + 7, x0);
        poly.push_back(ImVec2{x0, max.y});
        dl->AddConcavePolyFilled(poly.Data, poly.Size, IM_COL32(255, 226, 176, 210));
    }
    if (pct > 0.0f) {
        const float fx = min.x + w * pct;
        const float depth = std::min(h * 0.7f, fx - min.x);
        const float step = 8.0f * scale;
        // Fixed spacing from the left so the jitter does not shift as HP changes.
        int stops = 0;
        while (min.x + static_cast<float>(stops + 1) * step < fx - depth) {
            ++stops;
        }
        poly.resize(0);
        poly.push_back(ImVec2{min.x, min.y});
        for (int i = 1; i <= stops; ++i) {
            poly.push_back(ImVec2{min.x + static_cast<float>(i) * step,
                                  min.y + 0.5f * scale * (hash01(i, seed + 11) * 2.0f - 1.0f)});
        }
        tornEdge(fx, depth, seed + 13, min.x);
        for (int i = stops; i >= 1; --i) {
            poly.push_back(ImVec2{min.x + static_cast<float>(i) * step,
                                  max.y + 0.5f * scale * (hash01(i, seed + 12) * 2.0f - 1.0f)});
        }
        poly.push_back(ImVec2{min.x, max.y});
        const int v0 = dl->VtxBuffer.Size;
        dl->AddConcavePolyFilled(poly.Data, poly.Size, fillTop);
        shadeVertical(dl, v0, dl->VtxBuffer.Size, min.y, max.y, fillTop, fillBottom);
        const float glossEnd = fx - depth;
        if (glossEnd > min.x + 2.0f) {
            dl->AddRectFilled(ImVec2{min.x + 1.0f, min.y + 1.0f}, ImVec2{glossEnd, min.y + h * 0.36f},
                              IM_COL32(255, 255, 255, 24));
        }
    }

    // Blood running off the bar after a hit.
    if (drip > 0.0f && drip < 1.0f) {
        const float x0 = min.x + w * pct;
        const float x1 = std::max(min.x + w * chipPct, x0 + h);
        const float alpha = 1.0f - drip * drip;
        for (int d = 0; d < 3; ++d) {
            const float x = x0 + (x1 - x0) * hash01(d, seed + 21);
            if (x > max.x) {
                continue;
            }
            const float len = (4.0f + 12.0f * hash01(d, seed + 22)) * scale * drip;
            const float thick = (1.4f + 1.2f * hash01(d, seed + 23)) * scale;
            const ImU32 c = withAlpha(fillBottom, alpha);
            dl->AddLine(ImVec2{x, max.y}, ImVec2{x, fMax.y + len}, c, thick);
            dl->AddCircleFilled(ImVec2{x, fMax.y + len}, thick * 0.75f, c, 8);
        }
    }

    const ImVec2 rect[4] = {fMin, {fMax.x, fMin.y}, fMax, {fMin.x, fMax.y}};
    roughPolyline(dl, rect, 4, true, seed + 31, 0.8f * scale, 6.0f * scale, IM_COL32(0, 0, 0, 200),
                  std::max(1.0f, scale) * 2.4f);
    roughPolyline(dl, rect, 4, true, seed + 31, 0.8f * scale, 6.0f * scale, border, std::max(1.0f, scale));

    // Thorned caps with nail heads.
    const float cy = (min.y + max.y) * 0.5f;
    for (int side = 0; side < 2; ++side) {
        const float dir = side == 0 ? -1.0f : 1.0f;
        const float ex = side == 0 ? fMin.x : fMax.x;
        const float len = (h * 0.9f + 6.0f * scale) * (0.85f + 0.3f * hash01(side, seed + 41));
        const ImVec2 tip{ex + dir * len, cy + (hash01(side, seed + 42) - 0.5f) * h * 0.4f};
        const ImVec2 b0{ex - dir * 2.0f * scale, cy - h * 0.55f - pad};
        const ImVec2 b1{ex - dir * 2.0f * scale, cy + h * 0.55f + pad};
        const ImVec2 spike[3] = {side == 0 ? b1 : b0, tip, side == 0 ? b0 : b1}; // clockwise
        dl->AddConvexPolyFilled(spike, 3, col::kPanel);
        dl->AddPolyline(spike, 3, border, ImDrawFlags_Closed, std::max(1.0f, scale));

        // A small thorn growing off the frame near the cap.
        const float tx = ex - dir * (h * 0.6f + 6.0f * scale * hash01(side, seed + 43));
        const bool up = hash01(side, seed + 44) < 0.5f;
        const float ty = up ? fMin.y : fMax.y;
        const float dy = up ? -1.0f : 1.0f;
        dl->AddTriangleFilled(ImVec2{tx - 2.2f * scale, ty}, ImVec2{tx + dir * 3.0f * scale, ty + dy * 4.5f * scale},
                              ImVec2{tx + 2.2f * scale, ty}, border);

        const ImVec2 nail{ex, cy};
        dl->AddCircleFilled(nail, h * 0.32f + scale, IM_COL32(30, 24, 22, 255), 12);
        dl->AddCircle(nail, h * 0.32f + scale, border, 12, std::max(1.0f, scale));
        dl->AddCircleFilled(ImVec2{nail.x - 0.6f * scale, nail.y - 0.6f * scale}, std::max(1.0f, h * 0.1f),
                            withAlpha(col::kBone, 0.5f), 6);
    }
}

void vignette(ImDrawList* dl, ImVec2 min, ImVec2 max, ImU32 color, float strength, float bandFraction) {
    if (strength <= 0.001f) {
        return;
    }
    const ImU32 edge = withAlpha(color, strength);
    const ImU32 clear = withAlpha(color, 0.0f);
    const float band = std::min(max.x - min.x, max.y - min.y) * bandFraction;
    dl->AddRectFilledMultiColor(min, ImVec2{max.x, min.y + band}, edge, edge, clear, clear);
    dl->AddRectFilledMultiColor(ImVec2{min.x, max.y - band}, max, clear, clear, edge, edge);
    dl->AddRectFilledMultiColor(min, ImVec2{min.x + band, max.y}, edge, clear, clear, edge);
    dl->AddRectFilledMultiColor(ImVec2{max.x - band, min.y}, max, clear, edge, edge, clear);
}

bool menuButton(const char* label, float fontSize, float width, float scale, bool alignLeft) {
    ImFont* font = fonts().heading;
    const ImVec2 labelSize = textSize(font, fontSize, label);
    const float height = fontSize * 1.55f;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton(label, ImVec2{width, height});
    const bool hovered = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    const bool held = ImGui::IsItemActive();

    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID id = ImGui::GetItemID();
    float t = storage->GetFloat(id, 0.0f);
    t = approach(t, hovered ? 1.0f : 0.0f, 14.0f);
    storage->SetFloat(id, t);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float indent = alignLeft ? 22.0f * scale : (width - labelSize.x) * 0.5f;
    const float shift = alignLeft ? 6.0f * scale * t : 0.0f;
    const ImVec2 textPos{pos.x + indent + shift, pos.y + (height - labelSize.y) * 0.5f};
    const ImU32 color = held ? col::kGold : lerpColor(col::kBone, col::kEmber, t);

    if (t > 0.01f) {
        const ImVec2 glowMin{pos.x, pos.y + height * 0.12f};
        const ImVec2 glowMax{pos.x + width, pos.y + height * 0.88f};
        const ImU32 g0 = withAlpha(col::kEmberDeep, 0.22f * t);
        const ImU32 g1 = withAlpha(col::kEmberDeep, 0.0f);
        if (alignLeft) {
            dl->AddRectFilledMultiColor(glowMin, glowMax, g0, g1, g1, g0);
        } else {
            const float mid = (glowMin.x + glowMax.x) * 0.5f;
            dl->AddRectFilledMultiColor(glowMin, ImVec2{mid, glowMax.y}, g1, g0, g0, g1);
            dl->AddRectFilledMultiColor(ImVec2{mid, glowMin.y}, glowMax, g0, g1, g1, g0);
        }
        const float markerX = textPos.x - 12.0f * scale;
        diamond(dl, ImVec2{markerX, textPos.y + labelSize.y * 0.55f}, 4.5f * scale * t, withAlpha(col::kEmber, t));
        const float lineY = textPos.y + labelSize.y + 3.0f * scale;
        dl->AddLine(ImVec2{textPos.x, lineY}, ImVec2{textPos.x + labelSize.x * t, lineY}, withAlpha(col::kEmber, t),
                    std::max(1.0f, 1.5f * scale));
    }
    text(dl, font, fontSize, textPos, color, label, 1.5f);
    return pressed;
}

} // namespace nine::ui
