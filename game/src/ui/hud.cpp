#include "ui/hud.hpp"

#include "ui/theme.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <cstring>

namespace nine::ui {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kLowHpThreshold = 0.25f;
constexpr float kMoteFlight = 0.95f; // seconds a bit of Nox flies
constexpr float kNoxSwell = 6.0f;    // seconds the call stays unfolded
constexpr float kPureSwell = 10.0f;
constexpr float kSwellAgain = 24.0f; // unspent this long in quiet: it unfolds again

constexpr ImU32 kFire = IM_COL32(255, 92, 18, 255);
constexpr ImU32 kFireCore = IM_COL32(255, 216, 132, 255);
constexpr ImU32 kSoul = IM_COL32(136, 70, 232, 255);
constexpr ImU32 kSoulCore = IM_COL32(222, 196, 255, 255);
constexpr ImU32 kSoulText = IM_COL32(204, 172, 255, 255);
constexpr ImU32 kPure = IM_COL32(255, 168, 40, 255);
constexpr ImU32 kPureCore = IM_COL32(255, 248, 220, 255);
constexpr ImU32 kPureText = IM_COL32(255, 222, 140, 255);
constexpr ImU32 kWhite = IM_COL32(255, 255, 255, 255);

[[nodiscard]] float pulse(float time, float speed) {
    return 0.5f + 0.5f * std::sin(time * speed);
}
[[nodiscard]] float sat(float v) {
    return std::clamp(v, 0.0f, 1.0f);
}
[[nodiscard]] float ease(float t) {
    t = sat(t);
    return t * t * (3.0f - 2.0f * t);
}
[[nodiscard]] float mix(float a, float b, float t) {
    return a + (b - a) * t;
}
/// Moves `v` towards `to`, most of the way in 1 / rate seconds.
void follow(float& v, float to, float rate, float dt) {
    v += (to - v) * (1.0f - std::exp(-rate * dt));
}
[[nodiscard]] ImVec2 operator+(ImVec2 a, ImVec2 b) {
    return ImVec2{a.x + b.x, a.y + b.y};
}
[[nodiscard]] ImVec2 operator-(ImVec2 a, ImVec2 b) {
    return ImVec2{a.x - b.x, a.y - b.y};
}
[[nodiscard]] ImVec2 operator*(ImVec2 a, float k) {
    return ImVec2{a.x * k, a.y * k};
}
[[nodiscard]] ImVec2 polar(float angle, float r) {
    return ImVec2{std::cos(angle) * r, std::sin(angle) * r};
}

} // namespace

void keyCap(ImDrawList* dl, ImVec2 center, const char* key, float size, float s, ImU32 border, ImU32 ink, float alpha) {
    ImFont* font = fonts().bold;
    const ImVec2 ts = textSize(font, size, key);
    const float hx = std::max(ts.x * 0.5f + size * 0.48f, size * 0.80f);
    const float hy = size * 0.76f;
    const float cut = size * 0.26f;
    const auto plate = [&](float grow, ImU32 color, bool filled, float thickness) {
        const float x = hx + grow;
        const float y = hy + grow;
        const ImVec2 p[8] = {center + ImVec2{-x + cut, -y}, center + ImVec2{x - cut, -y}, center + ImVec2{x, -y + cut}, center + ImVec2{x, y - cut},
                             center + ImVec2{x - cut, y},   center + ImVec2{-x + cut, y}, center + ImVec2{-x, y - cut}, center + ImVec2{-x, -y + cut}};
        if (filled) {
            dl->AddConvexPolyFilled(p, 8, color);
        } else {
            dl->AddPolyline(p, 8, color, ImDrawFlags_Closed, thickness);
        }
    };
    plate(1.6f * s, IM_COL32(0, 0, 0, static_cast<int>(150.0f * alpha)), true, 0.0f);
    plate(0.0f, withAlpha(IM_COL32(24, 19, 19, 255), 0.96f * alpha), true, 0.0f);
    dl->AddLine(center + ImVec2{-hx + cut, -hy + s}, center + ImVec2{hx - cut, -hy + s}, withAlpha(kWhite, 0.14f * alpha), s);
    plate(0.0f, withAlpha(border, alpha), false, std::max(1.0f, 1.1f * s));
    dl->AddText(font, size, ImVec2{center.x - ts.x * 0.5f, center.y - ts.y * 0.5f}, withAlpha(ink, alpha), key);
}

float keyCapWidth(const char* key, float size) {
    return 2.0f * std::max(textSize(fonts().bold, size, key).x * 0.5f + size * 0.48f, size * 0.80f);
}

namespace {

/// The medallion at the upper left and the purse beside it: Nox in the upper row, Pure Nox as far under its middle.
struct Purse {
    ImVec2 medallion;
    float half; ///< Of the medallion's picture. render_frames.py: ring_level 0.82 / 1.15 of it is the hole.
    ImVec2 nox;
    ImVec2 pureNox;
};
constexpr float kMedallion = 30.0f;

Purse purseAt(float s) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    Purse p{};
    p.half = kMedallion * s / 0.713f;
    p.medallion = {vp->WorkPos.x + 16.0f * s + p.half, vp->WorkPos.y + 14.0f * s + p.half};
    p.nox = p.medallion + ImVec2{p.half + 24.0f * s, -18.0f * s};
    p.pureNox = p.medallion + ImVec2{p.half + 24.0f * s, 18.0f * s};
    return p;
}

/// Part of a circle, clockwise from 12 o'clock.
void arc(ImDrawList* dl, ImVec2 c, float r, float from, float to, ImU32 color, float thickness) {
    if (to - from <= 0.001f) {
        return;
    }
    const float a0 = -0.5f * kPi + from * 2.0f * kPi;
    const float a1 = -0.5f * kPi + to * 2.0f * kPi;
    dl->PathArcTo(c, r, a0, a1, std::max(4, static_cast<int>(64.0f * (to - from))));
    dl->PathStroke(color, ImDrawFlags_None, thickness);
}

/// A textured disc; `level` 0..1 cuts it off above that height (1: whole).
void disc(ImDrawList* dl, ImTextureRef tex, ImVec2 c, float r, float level, ImU32 tint) {
    static ImVector<ImVec2> circle;
    static ImVector<ImVec2> cut;
    circle.resize(0);
    constexpr int kSides = 56;
    for (int i = 0; i < kSides; ++i) {
        circle.push_back(c + polar(2.0f * kPi * static_cast<float>(i) / kSides, r));
    }
    const ImVec2 min = c - ImVec2{r, r};
    const ImVec2 max = c + ImVec2{r, r};
    if (level < 1.0f) {
        clipConvex(circle, ImVec2{c.x, max.y - 2.0f * r * level}, ImVec2{0.0f, 1.0f}, cut);
        imagePolygon(dl, tex, cut, min, max, tint);
    } else {
        imagePolygon(dl, tex, circle, min, max, tint);
    }
}

/// Text with room between the letters that spreads and fades in from the middle (`shown` 0..1).
void spreadText(ImDrawList* dl, ImFont* font, float size, float cx, float y, const char* str, float tracking, float shown, ImU32 color,
                ImU32 halo, float haloRadius) {
    struct Letter {
        char utf8[5];
        float x;
        float w;
    };
    static ImVector<Letter> letters;
    letters.resize(0);
    float width = 0.0f;
    for (const char* p = str; *p != '\0';) {
        const auto lead = static_cast<unsigned char>(*p);
        const int bytes = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        Letter l{};
        for (int i = 0; i < bytes && *p != '\0'; ++i) {
            l.utf8[i] = *p++;
        }
        l.x = width;
        l.w = textSize(font, size, l.utf8).x;
        width += l.w + tracking;
        letters.push_back(l);
    }
    width -= tracking;
    const auto each = [&](bool shade) {
        for (const Letter& l : letters) {
            const float off = std::abs((l.x + l.w * 0.5f) / std::max(1.0f, width) * 2.0f - 1.0f);
            const float a = ease(shown * 1.9f - 0.9f * off);
            if (a <= 0.004f) {
                continue;
            }
            const ImVec2 at{cx - width * 0.5f + l.x, y};
            if (shade) {
                for (int i = 0; i < 20; ++i) {
                    const float ring = i < 8 ? 0.45f : 1.0f;
                    const ImVec2 d = polar(static_cast<float>(i) * (i < 8 ? kPi / 4.0f : kPi / 6.0f), haloRadius * ring);
                    dl->AddText(font, size, at + d, withAlpha(halo, a * 0.13f), l.utf8);
                }
            } else {
                dl->AddText(font, size, at, withAlpha(color, a), l.utf8);
            }
        }
    };
    each(true); // all halos lie under all letters
    each(false);
}

} // namespace

const char* artFile(Art art) {
    static constexpr const char* kFiles[kArtCount] = {
        "ui/icons/wave.png",         "ui/icons/dash.png",       "ui/icons/barrier.png",   "ui/icons/ult.png",
        "ui/hud/ring.png",           "ui/hud/ring_heat.png",    "ui/hud/ring_level.png",  "ui/hud/ring_level_heat.png",
        "ui/hud/ring_ult.png",       "ui/hud/ring_ult_heat.png", "ui/hud/bar.png",        "ui/hud/bar_heat.png",
        "ui/hud/slag.png",           "ui/hud/slag_heat.png",    "ui/hud/lava.png",        "ui/hud/flame_body.png",
        "ui/hud/flame_core.png",     "ui/hud/nox.png",          "ui/hud/pure_nox.png",    "ui/hud/glow.png",
        "ui/hud/rays.png",           "ui/hud/smoke.png",        "ui/hud/rule.png",
        "ui/hud/curse_stones.png",   "ui/hud/curse_signs.png", "ui/hud/skill_emblems.png",
        "ui/hud/skill_emblems_cold.png", "ui/hud/skill_signs.png"};
    return kFiles[static_cast<size_t>(art)];
}

bool Hud::has(Art art) const {
    const ImTextureRef& t = art_[static_cast<size_t>(art)];
    return t._TexData != nullptr || t._TexID != ImTextureID_Invalid;
}

void Hud::image(ImDrawList* dl, Art art, ImVec2 c, ImVec2 half, ImU32 tint) const {
    if (has(art) && (tint & IM_COL32_A_MASK) != 0) {
        dl->AddImage(art_[static_cast<size_t>(art)], c - half, c + half, ImVec2{0.0f, 0.0f}, ImVec2{1.0f, 1.0f}, tint);
    }
}

void Hud::tile(ImDrawList* dl, Art art, int index, ImVec2 c, float half, ImU32 tint) const {
    if (has(art) && (tint & IM_COL32_A_MASK) != 0) {
        const ImVec2 uv{0.25f * static_cast<float>(index % 4), 0.25f * static_cast<float>(index / 4)};
        dl->AddImage(art_[static_cast<size_t>(art)], c - ImVec2{half, half}, c + ImVec2{half, half}, uv, uv + ImVec2{0.25f, 0.25f}, tint);
    }
}

void Hud::tileDisc(ImDrawList* dl, Art art, int index, ImVec2 c, float r, ImU32 tint) const {
    if (!has(art) || (tint & IM_COL32_A_MASK) == 0) {
        return;
    }
    static ImVector<ImVec2> circle;
    circle.resize(0);
    constexpr int kSides = 48;
    for (int i = 0; i < kSides; ++i) {
        circle.push_back(c + polar(2.0f * kPi * static_cast<float>(i) / kSides, r));
    }
    const ImVec2 sheet = c - ImVec2{r * static_cast<float>(1 + 2 * (index % 4)), r * static_cast<float>(1 + 2 * (index / 4))}; // its upper left corner
    imagePolygon(dl, art_[static_cast<size_t>(art)], circle, sheet, sheet + ImVec2{8.0f * r, 8.0f * r}, tint);
}

void Hud::imageTurned(ImDrawList* dl, Art art, ImVec2 c, float half, float angle, ImU32 tint) const {
    if (!has(art) || (tint & IM_COL32_A_MASK) == 0) {
        return;
    }
    const ImVec2 u = polar(angle, half);
    const ImVec2 v{-u.y, u.x};
    dl->AddImageQuad(art_[static_cast<size_t>(art)], c - u - v, c + u - v, c + u + v, c - u + v, ImVec2{0, 0}, ImVec2{1, 0}, ImVec2{1, 1},
                     ImVec2{0, 1}, tint);
}

void Hud::flameRing(ImDrawList* dl, ImVec2 c, float radius, ImU32 body, ImU32 core, float speed, float phase) const {
    if (!has(Art::FlameBody) || !has(Art::FlameCore)) {
        return;
    }
    constexpr int kFrames = 16;
    const float half = radius / 0.60f; // the ring's place in a frame: compose.py `flame_ring`
    const ImVec2 at{c.x, c.y - 0.10f * half};
    const float t = std::fmod(time_ * speed + phase * kFrames, static_cast<float>(kFrames));
    const int first = static_cast<int>(t) % kFrames;
    const float blend = t - std::floor(t);
    for (int k = 0; k < 2; ++k) {
        const int f = (first + k) % kFrames;
        const float a = k == 0 ? 1.0f - blend : blend;
        const ImVec2 uv0{static_cast<float>(f % 4) * 0.25f + 0.002f, static_cast<float>(f / 4) * 0.25f + 0.002f};
        const ImVec2 uv1{uv0.x + 0.246f, uv0.y + 0.246f};
        const ImVec2 h{half, half};
        dl->AddImage(art_[static_cast<size_t>(Art::FlameBody)], at - h, at + h, uv0, uv1, withAlpha(body, a));
        dl->AddImage(art_[static_cast<size_t>(Art::FlameCore)], at - h, at + h, uv0, uv1, withAlpha(core, a));
    }
}

void Hud::lavaFill(ImDrawList* dl, ImVec2 min, ImVec2 max, float lap, ImU32 tint, int seed) const {
    if (max.x - min.x < 0.5f) {
        return;
    }
    // Strips from top to bottom, each ending a little elsewhere: the melt laps at its end.
    constexpr int kStrips = 7;
    const float h = max.y - min.y;
    const float tile = h * 8.0f; // one repeat of the texture
    const float scroll = std::fmod(time_ * 0.055f + 0.37f * static_cast<float>(seed), 1.0f);
    const auto endAt = [&](float v) {
        const float bulge = std::sin(v * kPi); // surface tension: fullest in the middle
        return std::max(min.x, max.x - lap * (1.0f - bulge) * 0.8f +
                                   lap * 0.35f * std::sin(time_ * 3.1f + v * 5.0f + static_cast<float>(seed)) * bulge);
    };
    const bool textured = has(Art::Lava);
    if (textured) {
        dl->PushTexture(art_[static_cast<size_t>(Art::Lava)]);
    }
    const ImVec2 white = ImGui::GetFontTexUvWhitePixel();
    for (int i = 0; i < kStrips; ++i) {
        const float v0 = static_cast<float>(i) / kStrips;
        const float v1 = static_cast<float>(i + 1) / kStrips;
        const float y0 = min.y + h * v0;
        const float y1 = min.y + h * v1;
        const float e0 = endAt(v0);
        const float e1 = endAt(v1);
        const float last = std::max(e0, e1);
        float x = min.x;
        while (x < last - 0.01f) {
            const float u = scroll + (x - min.x) / tile;
            const float cell = std::floor(u + 1.0e-4f);
            const float next = std::min(last, min.x + (cell + 1.0f - scroll) * tile);
            const auto put = [&](float px, float py, float v, float end) {
                const float cx = std::min(px, end);
                dl->PrimWriteVtx(ImVec2{cx, py}, textured ? ImVec2{std::clamp(scroll + (cx - min.x) / tile - cell, 0.001f, 0.999f), v} : white,
                                 textured ? tint : lerpColor(tint, col::kEmberDeep, 0.5f));
            };
            dl->PrimReserve(6, 4);
            const unsigned int base = dl->_VtxCurrentIdx;
            for (const unsigned int k : {0u, 1u, 2u, 0u, 2u, 3u}) {
                dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + k));
            }
            put(x, y0, v0, e0);
            put(next, y0, v0, e0);
            put(next, y1, v1, e1);
            put(x, y1, v1, e1);
            x = next + 0.001f;
        }
    }
    if (textured) {
        dl->PopTexture();
    }
}

void Hud::animate(const HudModel& m, float dt, float s) {
    if (!initialized_) {
        chipHp_ = lastHp_ = m.hp;
        chipDelay_ = hurt_ = healGlow_ = barrierShown_ = 0.0f;
        readyFlash_.fill(0.0f);
        for (size_t i = 0; i < m.abilities.size(); ++i) {
            wasCooling_[i] = m.abilities[i].cooldown > 0.0f;
            slotHeat_[i] = wasCooling_[i] ? 0.0f : 1.0f;
        }
        pipHeat_.clear();
        lastNox_ = noxShown_ = m.nox;
        lastPure_ = pureShown_ = m.pureNox;
        noxPulse_ = purePulse_ = xpGlow_ = 0.0f;
        xpShown_ = static_cast<float>(m.level) + static_cast<float>(m.xp) / static_cast<float>(std::max(1, m.xpNext));
        motes_.clear();
        call_ = PowerCall::None;
        callShown_ = callSwell_ = swellTime_ = sinceSwell_ = 0.0f;
        wasLull_ = false;
        waveSeen_ = waveTotal_ = 0;
        initialized_ = true;
    }

    // Health
    if (m.hp < lastHp_ - 0.01f) {
        chipDelay_ = 0.45f;
        hurt_ = 1.0f;
    }
    hurt_ = std::max(0.0f, hurt_ - dt * 2.2f);
    if (m.hp >= chipHp_) {
        chipHp_ = m.hp;
    } else if (chipDelay_ > 0.0f) {
        chipDelay_ -= dt;
    } else {
        chipHp_ = std::max(m.hp, chipHp_ - m.maxHp * 0.6f * dt);
    }
    healGlow_ = m.hp > lastHp_ + 0.01f ? 1.0f : std::max(0.0f, healGlow_ - dt * 1.4f);
    lastHp_ = m.hp;
    follow(barrierShown_, sat(m.barrierPct), 14.0f, dt);

    // Ammo: a round cools at once when it is thrown and heats up through the reload.
    pipHeat_.resize(static_cast<size_t>(std::max(0, m.clipSize)), 1.0f);
    for (int i = 0; i < m.clipSize; ++i) {
        float want = i < m.shotsLeft ? 1.0f : 0.0f;
        if (m.reloading) {
            want = sat(m.reloadProgress * static_cast<float>(m.clipSize) - static_cast<float>(i));
        }
        follow(pipHeat_[static_cast<size_t>(i)], want, 16.0f, dt);
    }

    // Abilities
    for (size_t i = 0; i < m.abilities.size(); ++i) {
        const AbilitySlot& slot = m.abilities[i];
        const bool cooling = slot.cooldown > 0.0f;
        if (wasCooling_[i] && !cooling) {
            readyFlash_[i] = 1.0f;
        }
        wasCooling_[i] = cooling;
        readyFlash_[i] = std::max(0.0f, readyFlash_[i] - dt * (i == 3 ? 1.1f : 2.0f));
        const float done = slot.cooldownMax > 0.0f ? 1.0f - sat(slot.cooldown / slot.cooldownMax) : 1.0f;
        follow(slotHeat_[i], slot.active > 0.0f || !cooling ? 1.0f : 0.34f * done * done, 9.0f, dt);
    }

    // XP fills, and runs on past a level instead of jumping back.
    const float xp = static_cast<float>(m.level) + sat(static_cast<float>(m.xp) / static_cast<float>(std::max(1, m.xpNext)));
    if (xp > xpShown_ + 0.002f) {
        xpGlow_ = 1.0f;
        follow(xpShown_, xp, 4.5f, dt);
    } else {
        xpShown_ = xp;
        xpGlow_ = std::max(0.0f, xpGlow_ - dt * 1.5f);
    }

    // Nox flies from him to the counter, so the eye follows it there.
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 him{vp->WorkPos.x + vp->WorkSize.x * 0.5f, vp->WorkPos.y + vp->WorkSize.y * 0.60f};
    const auto launch = [&](int count, bool pure) {
        for (int i = 0; i < count; ++i) {
            const int seed = i * 7 + (pure ? 900 : 700);
            Mote mote;
            mote.from = him + ImVec2{(hash01(i, seed) - 0.5f) * 130.0f * s, (hash01(i, seed + 1) - 0.5f) * 110.0f * s};
            mote.bend = him + ImVec2{(hash01(i, seed + 2) - 0.72f) * 420.0f * s, -(0.35f + hash01(i, seed + 3)) * 190.0f * s};
            mote.age = -(pure ? 0.25f : 0.0f) - 0.05f * static_cast<float>(i);
            mote.life = kMoteFlight * (0.85f + 0.3f * hash01(i, seed + 4));
            mote.pure = pure;
            motes_.push_back(mote);
        }
    };
    if (m.nox > lastNox_) {
        launch(std::min(14, 5 * (m.nox - lastNox_)), false);
    }
    if (m.pureNox > lastPure_) {
        launch(7, true);
    }
    lastNox_ = m.nox;
    lastPure_ = m.pureNox;
    noxPulse_ = std::max(0.0f, noxPulse_ - dt * 1.8f);
    purePulse_ = std::max(0.0f, purePulse_ - dt * 1.3f);
    bool noxUnderway = false;
    bool pureUnderway = false;
    for (Mote& mote : motes_) {
        mote.age += dt;
        if (mote.age >= mote.life) {
            (mote.pure ? purePulse_ : noxPulse_) = 1.0f;
            (mote.pure ? pureShown_ : noxShown_) = mote.pure ? m.pureNox : m.nox;
        }
        (mote.pure ? pureUnderway : noxUnderway) = true;
    }
    std::erase_if(motes_, [](const Mote& mote) { return mote.age >= mote.life; });
    if (!noxUnderway || m.nox < noxShown_) {
        noxShown_ = m.nox;
    }
    if (!pureUnderway || m.pureNox < pureShown_) {
        pureShown_ = m.pureNox;
    }

    // The call to spend it: unfolds when there is something new to buy and when things go quiet, and rests in between.
    const float hold = m.powerCall >= PowerCall::PurePath ? kPureSwell : kNoxSwell;
    if (m.powerCall != PowerCall::None) {
        const bool stronger = call_ == PowerCall::None || callShown_ <= 0.0f || m.powerCall > call_;
        const bool quiet = m.lull && (!wasLull_ || sinceSwell_ > kSwellAgain);
        if (stronger || noxPulse_ >= 1.0f || purePulse_ >= 1.0f || quiet) {
            swellTime_ = hold;
            sinceSwell_ = 0.0f;
        }
        call_ = m.powerCall;
    } else {
        swellTime_ = 0.0f;
    }
    wasLull_ = m.lull;
    sinceSwell_ += dt;
    swellTime_ = std::max(0.0f, swellTime_ - dt);
    follow(callSwell_, swellTime_ > 0.0f ? 1.0f : 0.0f, swellTime_ > 0.0f ? 9.0f : 3.0f, dt);
    const float shown = callShown_ + (m.powerCall != PowerCall::None ? dt / 0.30f : -dt / 0.45f);
    callShown_ = sat(shown);

    if (waveSeen_ != m.wave || m.enemiesAlive > waveTotal_) {
        waveTotal_ = waveSeen_ != m.wave ? m.enemiesAlive : std::max(waveTotal_, m.enemiesAlive);
        waveSeen_ = m.wave;
    }
}

void Hud::draw(const HudModel& m, float s) {
    const float dt = ImGui::GetIO().DeltaTime;
    time_ += dt;
    animate(m, dt, s);

    // Madness: low HP, ink and fresh wounds make the text bleed.
    const float hpRatio = m.maxHp > 0.0f ? sat(m.hp / m.maxHp) : 0.0f;
    float mad = 0.0f;
    if (hpRatio <= kLowHpThreshold && m.hp > 0.0f) {
        mad = 0.3f + 0.7f * (1.0f - hpRatio / kLowHpThreshold);
    }
    if (m.slowed) {
        mad = std::max(mad, 0.45f);
    }
    setMadness(std::max(mad, m.damageFlash * 0.5f));

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    drawScreenEffects(dl, m, s);
    if (!m.skillTreeOpen) { // the tree covers the screen and shows level and Nox itself
        drawEnemies(dl, m, s);
        drawPopups(dl, m, s);
        drawFinisherPrompt(dl, m, s);
        drawCrosshair(dl, m, s);
        drawObjective(dl, m, s);
        drawBanner(dl, m, s);
        drawVitals(dl, m, s);
        drawAbilities(dl, m, s);
        drawProgress(dl, m, s);
        drawMotes(dl, s);
    }

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    char fpsLabel[32];
    std::snprintf(fpsLabel, sizeof(fpsLabel), "%.0f FPS", m.fps);
    const ImVec2 fs = textSize(fonts().body, 11.0f * s, fpsLabel);
    text(dl, fonts().body, 11.0f * s, ImVec2{vp->WorkPos.x + vp->WorkSize.x - fs.x - 12.0f * s, vp->WorkPos.y + 8.0f * s},
         withAlpha(col::kBoneDim, 0.6f), fpsLabel);
    setMadness(0.0f); // menus drawn after the HUD stay steady
}

// --- Lower left: health, barrier, ammo -----------------------------------------------------------

void Hud::drawVitals(ImDrawList* dl, const HudModel& m, float s) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    // The frame's picture is 8 x 1.1 units; its slot runs x -3.60..3.57, y -0.225..0.225 (render_frames.py `bar`).
    const float unit = 41.0f * s;
    const ImVec2 half{4.0f * unit, 0.55f * unit};
    const float shake = hurt_ * hurt_ * 3.0f * s;
    const ImVec2 c{vp->WorkPos.x + 20.0f * s + half.x + shake * std::sin(time_ * 71.0f),
                   vp->WorkPos.y + vp->WorkSize.y - 18.0f * s - half.y + shake * std::cos(time_ * 57.0f)};
    const ImVec2 min{c.x - 3.60f * unit, c.y - 0.235f * unit};
    const ImVec2 max{c.x + 3.57f * unit, c.y + 0.235f * unit};
    const float w = max.x - min.x;
    const float h = max.y - min.y;
    const float pct = m.maxHp > 0.0f ? sat(m.hp / m.maxHp) : 0.0f;
    const float chip = m.maxHp > 0.0f ? sat(chipHp_ / m.maxHp) : 0.0f;
    const bool low = pct <= kLowHpThreshold && m.hp > 0.0f;
    const float beat = low ? std::pow(pulse(time_, 6.5f), 2.0f) : 0.0f;

    image(dl, Art::Glow, c, ImVec2{half.x * 1.12f, half.y * 2.6f}, IM_COL32(0, 0, 0, 120));
    if (healGlow_ > 0.0f || low) {
        image(dl, Art::Glow, c, ImVec2{half.x * 1.15f, half.y * 3.2f},
              withAlpha(low && healGlow_ <= 0.0f ? col::kBloodBright : col::kEmber, std::max(0.42f * healGlow_, 0.40f * beat)));
    }
    dl->AddRectFilledMultiColor(min, max, IM_COL32(5, 3, 4, 250), IM_COL32(5, 3, 4, 250), IM_COL32(26, 8, 9, 250), IM_COL32(26, 8, 9, 250));
    const float lap = h * 0.55f;
    if (chip > pct + 0.001f) {
        const ImVec2 to{min.x + w * chip, max.y};
        dl->AddRectFilledMultiColor(ImVec2{min.x + w * pct - lap, min.y}, to, IM_COL32(255, 226, 170, 235), IM_COL32(255, 176, 92, 235),
                                    IM_COL32(214, 92, 34, 235), IM_COL32(255, 190, 120, 235));
    }
    if (pct > 0.0f) {
        const float x = min.x + w * pct;
        const ImU32 tint = lerpColor(lerpColor(kWhite, IM_COL32(255, 190, 150, 255), 0.5f * beat), IM_COL32(255, 240, 190, 255), healGlow_);
        lavaFill(dl, min, ImVec2{x, max.y}, lap, tint, 1);
        // Its leading edge burns.
        dl->PushClipRect(min, max, true);
        image(dl, Art::Glow, ImVec2{x - lap * 0.35f, (min.y + max.y) * 0.5f}, ImVec2{h * 0.75f, h * 1.05f},
              withAlpha(lerpColor(IM_COL32(255, 190, 96, 255), kWhite, healGlow_), 0.60f + 0.20f * pulse(time_, 5.0f)));
        dl->PopClipRect();
    }
    if (hurt_ > 0.0f) {
        dl->AddRectFilled(min, max, withAlpha(IM_COL32(255, 236, 214, 255), 0.45f * hurt_ * hurt_));
    }

    // The barrier: a crust of gold over the blood, as long as it holds.
    if (barrierShown_ > 0.004f) {
        const float x = min.x + w * barrierShown_;
        const float y = min.y + h * 0.52f;
        dl->AddRectFilledMultiColor(min, ImVec2{x, y}, IM_COL32(255, 236, 170, 245), IM_COL32(255, 222, 140, 245), IM_COL32(214, 128, 34, 235),
                                    IM_COL32(190, 104, 26, 235));
        dl->AddLine(ImVec2{min.x, y}, ImVec2{x, y}, IM_COL32(40, 16, 6, 220), std::max(1.0f, s));
        for (int k = 1; min.x + static_cast<float>(k) * 26.0f * s < x; ++k) { // the joints between its plates
            const float jx = min.x + (static_cast<float>(k) * 26.0f + 8.0f * (hash01(k, 61) - 0.5f)) * s;
            dl->AddLine(ImVec2{jx + 2.5f * s, min.y}, ImVec2{jx - 2.5f * s, y}, IM_COL32(66, 30, 10, 200), std::max(1.0f, 1.2f * s));
        }
        image(dl, Art::Glow, ImVec2{x, (min.y + y) * 0.5f}, ImVec2{h * 0.6f, h * 0.8f}, withAlpha(kPureCore, 0.75f));
    }

    image(dl, Art::Bar, c, half);
    const ImU32 seam = lerpColor(low ? IM_COL32(255, 96, 74, 255) : kWhite, IM_COL32(255, 236, 170, 255), std::max(healGlow_, sat(barrierShown_ * 4.0f)));
    const float heat = std::max({low ? 0.35f + 0.65f * beat : 0.16f + 0.05f * pulse(time_, 1.3f), hurt_, healGlow_, 0.8f * sat(barrierShown_ * 4.0f)});
    image(dl, Art::BarHeat, c, half, withAlpha(seam, heat));

    // The number lies on the melt.
    char now[16];
    char of[16];
    std::snprintf(now, sizeof(now), "%.0f", std::ceil(std::max(0.0f, m.hp)));
    std::snprintf(of, sizeof(of), "/ %.0f", m.maxHp);
    const float big = 14.5f * s;
    const float little = 10.5f * s;
    const ImVec2 ns = textSize(fonts().bold, big, now);
    const ImVec2 os = textSize(fonts().semibold, little, of);
    const float tx = max.x - 9.0f * s - os.x;
    const auto outlined = [&](ImFont* font, float size, ImVec2 at, ImU32 color, const char* str) {
        for (int i = 0; i < 8; ++i) {
            dl->AddText(font, size, at + polar(static_cast<float>(i) * kPi / 4.0f, 1.3f * s), IM_COL32(18, 4, 4, 120), str);
        }
        text(dl, font, size, at, color, str, 0.0f);
    };
    outlined(fonts().bold, big, ImVec2{tx - ns.x - 4.0f * s, c.y - ns.y * 0.5f}, low ? IM_COL32(255, 214, 196, 255) : col::kBone, now);
    outlined(fonts().semibold, little, ImVec2{tx, c.y - os.y * 0.5f + 1.5f * s}, withAlpha(col::kBone, 0.75f), of);

    drawAmmo(dl, m, ImVec2{min.x + 6.0f * s, c.y - 0.50f * unit - 16.0f * s}, s);
}

void Hud::drawAmmo(ImDrawList* dl, const HudModel& m, ImVec2 at, float s) {
    const float gap = (m.clipSize > 8 ? 22.0f : 26.0f) * s;
    const float r = (m.clipSize > 8 ? 12.5f : 14.5f) * s;
    const bool last = m.shotsLeft == 1 && !m.reloading;
    image(dl, Art::Glow, at + ImVec2{gap * static_cast<float>(m.clipSize - 1) * 0.5f + r * 0.6f, 0.0f},
          ImVec2{gap * static_cast<float>(m.clipSize) * 0.72f, r * 1.9f}, IM_COL32(0, 0, 0, 105));
    for (int i = 0; i < m.clipSize; ++i) {
        const float heat = pipHeat_[static_cast<size_t>(i)];
        const float bob = 0.6f * s * std::sin(time_ * 2.0f + static_cast<float>(i) * 1.3f) * heat;
        const ImVec2 c{at.x + r * 0.7f + gap * static_cast<float>(i), at.y + bob};
        const float k = r * (0.80f + 0.20f * heat);
        if (heat > 0.05f) {
            image(dl, Art::Glow, c, ImVec2{k * 1.75f, k * 1.75f}, withAlpha(kFire, 0.38f * heat));
        }
        const int grey = static_cast<int>(mix(96.0f, 255.0f, heat));
        const float turn = 1.7f * static_cast<float>(i); // no two lumps alike
        imageTurned(dl, Art::Slag, c, k, turn, IM_COL32(grey, grey, grey, static_cast<int>(mix(170.0f, 255.0f, heat))));
        const float flicker = 0.86f + 0.14f * std::sin(time_ * (5.0f + static_cast<float>(i % 3)) + static_cast<float>(i) * 2.1f);
        const float alarm = last ? 0.45f + 0.55f * pulse(time_, 9.0f) : 1.0f;
        imageTurned(dl, Art::SlagHeat, c, k, turn, withAlpha(kWhite, heat * flicker * alarm));
    }

    // What is going on with him, to the right of the clip.
    float x = at.x + gap * static_cast<float>(m.clipSize) + 8.0f * s;
    const float size = 12.0f * s;
    const auto say = [&](const char* str, ImU32 color) {
        const ImVec2 ts = textSize(fonts().heading, size, str);
        image(dl, Art::Glow, ImVec2{x + ts.x * 0.5f, at.y}, ImVec2{ts.x * 0.72f, ts.y * 1.3f}, IM_COL32(0, 0, 0, 120));
        text(dl, fonts().heading, size, ImVec2{x, at.y - ts.y * 0.5f}, color, str, 1.3f);
        x += ts.x + 14.0f * s;
    };
    if (m.reloading) {
        say("RELOADING", withAlpha(lerpColor(col::kEmber, kFireCore, 0.45f), 0.80f + 0.20f * pulse(time_, 9.0f)));
    }
    if (m.slowed) {
        say("MIRED IN INK", kSoulText);
    } else if (m.swift > 0.0f) {
        say("SWIFT", withAlpha(col::kGold, 0.35f + 0.65f * sat(m.swift * 3.0f)));
    }
}

// --- Lower right: abilities ----------------------------------------------------------------------

void Hud::drawAbilities(ImDrawList* dl, const HudModel& m, float s) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float right = vp->WorkPos.x + vp->WorkSize.x - 18.0f * s;
    const float bottom = vp->WorkPos.y + vp->WorkSize.y - 30.0f * s;
    // Slot radii are those of the pictures inside the frames (render_frames.py: ring 0.80 / 1.15, ring_ult 0.72 / 1.2 of half).
    constexpr float kSmall = 28.0f;
    constexpr float kBig = 38.0f;
    constexpr float kStep = 78.0f;
    const ImVec2 ultC{right - (kBig + 17.0f) * s, bottom - (kBig + 7.0f) * s};

    image(dl, Art::Glow, ImVec2{ultC.x - 118.0f * s, bottom - 32.0f * s}, ImVec2{215.0f * s, 82.0f * s}, IM_COL32(0, 0, 0, 125));

    for (size_t i = 0; i < m.abilities.size(); ++i) {
        const AbilitySlot& slot = m.abilities[i];
        const bool ult = i == 3;
        const float r = (ult ? kBig : kSmall) * s;
        const float half = ult ? r / 0.60f : r / 0.696f;
        ImVec2 c = ult ? ultC : ImVec2{ultC.x - (kBig + 17.0f + 34.0f + kStep * static_cast<float>(2 - i)) * s, bottom - (kSmall + 7.0f) * s};
        const bool cooling = slot.cooldown > 0.0f && slot.cooldownMax > 0.0f;
        const bool active = slot.active > 0.0f && slot.activeMax > 0.0f;
        const float left = cooling ? sat(slot.cooldown / slot.cooldownMax) : 0.0f;
        const float flash = readyFlash_[i];
        const float heat = slotHeat_[i];
        const float grow = 1.0f + 0.10f * std::sin(sat(flash) * kPi) * flash;
        const Art icon = static_cast<Art>(static_cast<int>(Art::IconWave) + static_cast<int>(i));

        // Ready slots smoulder; the ultimate burns, and what is running burns brighter.
        const float glow = active ? 0.55f + 0.20f * pulse(time_, 7.0f) : (ult ? 0.34f : 0.20f) * heat * (0.85f + 0.15f * pulse(time_, 1.7f + 0.3f * static_cast<float>(i)));
        image(dl, Art::Glow, c, ImVec2{half * 1.35f, half * 1.35f}, withAlpha(kFire, cooling && !active ? 0.0f : glow));
        if (active || (ult && !cooling)) {
            const float a = active ? 1.0f : 0.72f;
            flameRing(dl, c, r * (ult ? 1.13f : 1.16f), withAlpha(kFire, a), withAlpha(kFireCore, 0.9f * a), active ? 15.0f : 9.0f,
                      0.21f * static_cast<float>(i));
        }

        dl->AddCircleFilled(c, r * 1.05f * grow, IM_COL32(9, 6, 7, 255), 48);
        if (has(icon)) {
            const ImTextureRef tex = art_[static_cast<size_t>(icon)];
            if (cooling && !active) { // cold, and the fire climbs back up through it
                disc(dl, tex, c, r * 1.03f, 1.0f, IM_COL32(74, 70, 80, 255));
                disc(dl, tex, c, r * 1.03f, 1.0f - left, IM_COL32(168, 150, 142, 255));
                const float y = c.y + r - 2.0f * r * (1.0f - left);
                const float x = std::sqrt(std::max(0.0f, r * r - (y - c.y) * (y - c.y)));
                dl->AddLine(ImVec2{c.x - x, y}, ImVec2{c.x + x, y}, withAlpha(kFire, 0.55f), 3.2f * s);
                dl->AddLine(ImVec2{c.x - x, y}, ImVec2{c.x + x, y}, withAlpha(kFireCore, 0.90f), std::max(1.0f, 1.2f * s));
            } else {
                disc(dl, tex, c, r * 1.03f * grow, 1.0f, kWhite);
            }
        }
        if (flash > 0.0f) {
            dl->AddCircleFilled(c, r * 1.03f, withAlpha(IM_COL32(255, 226, 170, 255), 0.65f * flash * flash), 48);
        }

        const ImVec2 h{half * grow, half * grow};
        const int stone = static_cast<int>(mix(150.0f, 255.0f, heat));
        image(dl, ult ? Art::RingUlt : Art::Ring, c, h, IM_COL32(stone, stone, stone, 255));
        image(dl, ult ? Art::RingUltHeat : Art::RingHeat, c, h, withAlpha(kWhite, sat(heat * (active ? 1.0f : 0.80f + 0.10f * pulse(time_, 2.2f)) + flash)));

        if (active) { // what is left of it runs round the rim
            const float pct = sat(slot.active / slot.activeMax);
            arc(dl, c, r * 0.93f, 0.0f, 1.0f, IM_COL32(0, 0, 0, 150), 5.0f * s);
            arc(dl, c, r * 0.93f, 0.0f, pct, withAlpha(kPure, 0.55f), 6.0f * s);
            arc(dl, c, r * 0.93f, 0.0f, pct, kPureCore, 2.6f * s);
        } else if (cooling) {
            char cd[16];
            std::snprintf(cd, sizeof(cd), slot.cooldown >= 1.0f ? "%.0f" : "%.1f", slot.cooldown >= 1.0f ? std::ceil(slot.cooldown) : slot.cooldown);
            const float size = (ult ? 25.0f : 20.0f) * s;
            const ImVec2 ts = textSize(fonts().bold, size, cd);
            const ImVec2 at{c.x - ts.x * 0.5f, c.y - ts.y * 0.5f};
            for (int k = 0; k < 8; ++k) {
                dl->AddText(fonts().bold, size, at + polar(static_cast<float>(k) * kPi / 4.0f, 1.8f * s), IM_COL32(8, 4, 4, 130), cd);
            }
            dl->AddText(fonts().bold, size, at, col::kBone, cd);
        }
        if (flash > 0.0f) {
            const float out = 1.0f - flash;
            dl->AddCircle(c, half * (0.82f + 0.60f * out), withAlpha(col::kGold, flash), 56, (1.0f + 3.0f * flash) * s);
        }

        // Charges (Twin Flow): lumps of slag on the crown, lit for each ready one.
        for (int k = 0; slot.chargesMax > 1 && k < slot.chargesMax; ++k) {
            const float a = -0.5f * kPi + (static_cast<float>(k) - 0.5f * static_cast<float>(slot.chargesMax - 1)) * 0.46f;
            const ImVec2 cc = c + polar(a, half * 0.86f);
            const bool lit = k < slot.charges;
            image(dl, Art::Glow, cc, ImVec2{15.0f * s, 15.0f * s}, withAlpha(lit ? kFire : IM_COL32(0, 0, 0, 255), 0.6f));
            image(dl, Art::Slag, cc, ImVec2{8.5f * s, 8.5f * s}, lit ? kWhite : IM_COL32(120, 120, 120, 255));
            image(dl, Art::SlagHeat, cc, ImVec2{8.5f * s, 8.5f * s}, withAlpha(kWhite, lit ? 1.0f : 0.0f));
        }

        const bool ready = !cooling || active;
        keyCap(dl, ImVec2{c.x, bottom + (ult ? 5.0f : 3.0f) * s}, slot.key, 11.0f * s, s, ready ? (ult ? col::kGold : col::kBronze) : col::kBorderDim,
               ready ? col::kBone : col::kBoneDim);
    }
}

// --- Upper left: level, XP, Nox, and the call to spend it ----------------------------------------

void Hud::drawProgress(ImDrawList* dl, const HudModel& m, float s) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const Purse purse = purseAt(s);
    const float r = kMedallion * s;
    const float half = purse.half;
    const ImVec2 c = purse.medallion;
    const bool pure = call_ >= PowerCall::PurePath;
    const float call = ease(callShown_);
    const float levelUp = m.levelToast > 0 ? 1.0f - sat(m.levelToastAge / 0.9f) : 0.0f;

    image(dl, Art::Glow, c + ImVec2{70.0f * s, 0.0f}, ImVec2{215.0f * s, 92.0f * s}, IM_COL32(0, 0, 0, 175));

    // Behind the medallion: rays and gold for Pure Nox, soul light for Nox, fire on a level-up.
    if (call > 0.0f && pure) {
        const float beat = 0.80f + 0.20f * pulse(time_, 3.4f);
        const float reach = half * (1.75f + 0.55f * callSwell_);
        image(dl, Art::Glow, c, ImVec2{reach * 1.05f, reach * 1.05f}, withAlpha(kPure, (0.42f + 0.20f * callSwell_) * call * beat));
        imageTurned(dl, Art::Rays, c, reach, time_ * 0.16f, withAlpha(kPureText, (0.50f + 0.35f * callSwell_) * call * beat));
        imageTurned(dl, Art::Rays, c, reach * 0.85f, -time_ * 0.11f + 1.3f, withAlpha(kPureCore, (0.30f + 0.25f * callSwell_) * call));
    } else if (call > 0.0f) {
        const float beat = 0.75f + 0.25f * pulse(time_, 2.0f);
        const float reach = half * (1.35f + 0.35f * callSwell_);
        image(dl, Art::Glow, c, ImVec2{reach, reach}, withAlpha(kSoul, (0.50f + 0.25f * callSwell_) * call * beat));
    }
    if (levelUp > 0.0f) {
        imageTurned(dl, Art::Rays, c, half * (1.4f + 1.6f * (1.0f - levelUp)), time_ * 0.5f, withAlpha(kFireCore, levelUp));
    }
    if (call > 0.0f) {
        const float rest = pure ? 0.88f : 0.66f;
        const float a = call * mix(rest, 1.0f, callSwell_);
        flameRing(dl, c, half * 0.86f, withAlpha(pure ? kPure : kSoul, a), withAlpha(pure ? kPureCore : kSoulCore, a * (pure ? 1.0f : 0.8f)),
                  pure ? 13.0f : 9.0f, 0.0f);
    }

    // The medallion: XP runs round it as melt, the level stands in it.
    const float pop = 1.0f + 0.16f * levelUp * levelUp;
    dl->AddCircleFilled(c, r * 1.05f * pop, IM_COL32(10, 7, 8, 250), 56);
    image(dl, Art::Glow, c, ImVec2{r * 1.05f, r * 1.05f}, withAlpha(pure && call > 0.0f ? kPure : kFire, 0.16f + 0.5f * levelUp));
    const float xpR = r * 0.86f;
    const float frac = sat(xpShown_ - std::floor(xpShown_));
    arc(dl, c, xpR, 0.0f, 1.0f, IM_COL32(44, 30, 26, 255), 5.0f * s);
    arc(dl, c, xpR, 0.0f, frac, withAlpha(col::kEmberDeep, 0.65f), 7.0f * s);
    arc(dl, c, xpR, 0.0f, frac, lerpColor(col::kEmber, kPureCore, 0.65f * xpGlow_), 3.8f * s);
    if (frac > 0.01f) {
        const ImVec2 tip = c + polar(-0.5f * kPi + frac * 2.0f * kPi, xpR);
        const float g = (7.0f + 8.0f * xpGlow_) * s;
        image(dl, Art::Glow, tip, ImVec2{g, g}, withAlpha(kFireCore, 0.75f + 0.25f * xpGlow_));
    }
    char level[8];
    std::snprintf(level, sizeof(level), "%d", m.level);
    const float levelSize = (m.level >= 10 ? 22.0f : 25.0f) * s * pop;
    textCentered(dl, fonts().heading, 9.0f * s, c.x, c.y - 18.0f * s, col::kBoneDim, "LEVEL", 0.8f);
    const ImVec2 ls = textSize(fonts().bold, levelSize, level);
    text(dl, fonts().bold, levelSize, ImVec2{c.x - ls.x * 0.5f, c.y - ls.y * 0.5f + 5.5f * s}, lerpColor(col::kBone, kPureCore, levelUp), level, 1.2f);
    const ImVec2 h{half * pop, half * pop};
    image(dl, Art::RingLevel, c, h);
    const float seam = std::max({0.30f + 0.10f * pulse(time_, 1.6f), xpGlow_, levelUp, call * (0.65f + 0.35f * pulse(time_, pure ? 4.6f : 2.4f))});
    image(dl, Art::RingLevelHeat, c, h, withAlpha(call > 0.0f && !pure ? lerpColor(kWhite, IM_COL32(214, 150, 255, 255), call) : kWhite, seam));

    // The purse.
    const float values = 21.0f * s;
    const auto widthOf = [&](int value) { return textSize(fonts().bold, values, std::to_string(value).c_str()).x; };
    const float labelX = purse.nox.x + 24.0f * s + std::max(widthOf(noxShown_), widthOf(pureShown_)) + 9.0f * s;
    const auto row = [&](Art art, ImVec2 at, int value, const char* label, ImU32 color, ImU32 light, float beat) {
        const float k = 18.0f * s * (1.0f + 0.35f * beat);
        const bool any = value > 0;
        if (any) {
            image(dl, Art::Glow, at, ImVec2{k * 1.5f, k * 1.5f}, withAlpha(light, 0.30f + 0.5f * beat));
        }
        image(dl, art, at, ImVec2{k, k}, any ? kWhite : IM_COL32(150, 140, 150, 150));
        char v[16];
        std::snprintf(v, sizeof(v), "%d", value);
        const float vs = values * (1.0f + 0.22f * beat);
        const ImVec2 dim = textSize(fonts().bold, vs, v);
        const float x = at.x + 24.0f * s;
        text(dl, fonts().bold, vs, ImVec2{x, at.y - dim.y * 0.5f}, any ? lerpColor(col::kBone, light, beat) : col::kBoneDim, v, 1.2f);
        const ImVec2 lb = textSize(fonts().heading, 12.0f * s, label);
        text(dl, fonts().heading, 12.0f * s, ImVec2{labelX, at.y - lb.y * 0.5f}, any ? color : col::kBoneDim, label, 1.3f);
        return labelX + lb.x + 9.0f * s;
    };
    row(Art::Nox, purse.nox, noxShown_, "NOX", kSoulText, kSoulCore, noxPulse_);
    const float end = row(Art::PureNox, purse.pureNox, pureShown_, "PURE NOX", kPureText, kPureCore, purePulse_);
    if (m.pureNox == 0 && m.nextPureLevel > 0) { // something to look forward to
        char next[24];
        std::snprintf(next, sizeof(next), "AT LEVEL %d", m.nextPureLevel);
        const ImVec2 ns = textSize(fonts().heading, 11.0f * s, next);
        text(dl, fonts().heading, 11.0f * s, ImVec2{end, purse.pureNox.y - ns.y * 0.5f}, withAlpha(col::kBoneDim, 0.9f), next, 1.3f);
    }

    drawPowerCall(dl, m, ImVec2{vp->WorkPos.x + 22.0f * s, c.y + half + 8.0f * s}, s);
}

void Hud::drawPowerCall(ImDrawList* dl, const HudModel& m, ImVec2 at, float s) {
    const float toast = m.levelToast > 0 ? sat(m.levelToastAlpha) : 0.0f;
    const float call = ease(callShown_);
    if (toast <= 0.01f && call <= 0.01f) {
        return;
    }
    const bool pure = call_ >= PowerCall::PurePath;
    const float swell = std::max(callSwell_, toast);
    const float k = s * mix(pure ? 1.12f : 1.0f, pure ? 1.55f : 1.38f, swell);
    const float shown = std::max(toast, call);
    const ImU32 light = pure ? kPure : kSoul;
    const ImU32 color = pure ? kPureText : kSoulText;
    const float beat = pulse(time_, pure ? 4.6f : 2.4f);

    char title[48];
    char sub[64];
    switch (call_) {
    case PowerCall::PureReady:
        std::snprintf(title, sizeof(title), "PURE NOX BURNS");
        std::snprintf(sub, sizeof(sub), "Claim a major power");
        break;
    case PowerCall::PurePath:
        std::snprintf(title, sizeof(title), "PURE NOX WAITS");
        std::snprintf(sub, sizeof(sub), "Spend Nox to reach a major power");
        break;
    default:
        std::snprintf(title, sizeof(title), "POWER UP");
        std::snprintf(sub, sizeof(sub), m.skillsInReach == 1 ? "%d power within reach" : "%d powers within reach", m.skillsInReach);
        break;
    }

    const float keySize = 14.0f * k;
    const float keyW = keyCapWidth(m.skillTreeKey, keySize);
    const float titleSize = 17.0f * k;
    const float subSize = 12.5f * k;
    const float textX = at.x + keyW + 14.0f * k;
    const bool two = pure || swell > 0.02f; // at rest plain Nox is one line
    const float subA = pure ? 1.0f : sat(swell * 1.6f - 0.4f);
    const float cy = at.y + 19.0f * k;
    const float titleW = std::max(textSize(fonts().heading, titleSize, title).x, two ? textSize(fonts().body, subSize, sub).x : 0.0f);
    const float width = textX - at.x + titleW;

    image(dl, Art::Smoke, ImVec2{at.x + width * 0.5f, cy}, ImVec2{width * 0.95f, 44.0f * k}, withAlpha(IM_COL32(5, 3, 6, 255), 0.92f * shown));
    image(dl, Art::Glow, ImVec2{at.x + width * 0.42f, cy}, ImVec2{width * 0.78f, 34.0f * k},
          withAlpha(light, (pure ? 0.30f : 0.20f) * call * (0.55f + 0.45f * swell) * (0.7f + 0.3f * beat)));

    // The key: it glows, and for Pure Nox rings go out from it.
    const ImVec2 kc{at.x + keyW * 0.5f, cy};
    if (call > 0.0f) {
        image(dl, Art::Glow, kc, ImVec2{keyW * 1.15f, keySize * 2.4f}, withAlpha(light, (0.55f + 0.35f * beat) * call));
        for (int i = 0; i < (pure ? 2 : 1); ++i) {
            const float t = std::fmod(time_ * (pure ? 0.75f : 0.45f) + 0.5f * static_cast<float>(i), 1.0f);
            const float a = (1.0f - t) * (1.0f - t) * call * (pure ? 0.85f : 0.6f * swell);
            const ImVec2 g{keyW * 0.5f + 18.0f * k * t, keySize * 0.76f + 18.0f * k * t};
            dl->AddRect(kc - g, kc + g, withAlpha(color, a), 4.0f * k + 8.0f * k * t, 0, std::max(1.0f, 1.8f * k * (1.0f - t)));
        }
    }
    keyCap(dl, kc, m.skillTreeKey, keySize, k, lerpColor(color, kWhite, 0.4f * beat), kWhite, shown);

    // On a level-up the words are about the level first, then about what to do with it.
    const auto lines = [&](const char* top, const char* under, ImU32 topColor, float a, float underA) {
        if (a <= 0.01f) {
            return;
        }
        const ImVec2 ts = textSize(fonts().heading, titleSize, top);
        const float ty = cy - ts.y * (0.5f + 0.42f * underA);
        glowText(dl, fonts().heading, titleSize, ImVec2{textX, ty}, withAlpha(topColor, a), withAlpha(light, 0.8f * a), 3.5f * k, top);
        if (underA > 0.01f) {
            text(dl, fonts().body, subSize, ImVec2{textX, ty + ts.y * 0.96f}, withAlpha(col::kBone, a * underA), under, 1.3f);
        }
    };
    const float word = toast > 0.0f ? sat(toast * 1.4f) : 0.0f;
    lines(title, sub, lerpColor(color, kWhite, (pure ? 0.45f : 0.25f) * beat), call * (1.0f - word), subA);
    if (word > 0.0f) {
        char level[24];
        std::snprintf(level, sizeof(level), "LEVEL %d", m.levelToast);
        lines(level, m.levelToastSub != nullptr ? m.levelToastSub : "", kFireCore, word, 1.0f);
    }

    // Pure Nox throws sparks.
    if (pure && call > 0.0f) {
        for (int i = 0; i < 12; ++i) {
            const float t = std::fmod(time_ * (0.32f + 0.25f * hash01(i, 811)) + hash01(i, 812), 1.0f);
            const ImVec2 p{at.x + width * hash01(i, 813) + 7.0f * k * std::sin(time_ * 1.7f + static_cast<float>(i)), cy + 16.0f * k - 58.0f * k * t};
            const float a = std::sin(t * kPi) * call * (0.5f + 0.5f * swell);
            image(dl, Art::Glow, p, ImVec2{5.0f * k, 5.0f * k}, withAlpha(kPure, 0.8f * a));
            dl->AddCircleFilled(p, (0.7f + 0.7f * hash01(i, 814)) * k, withAlpha(kPureCore, a), 8);
        }
    }
}

void Hud::drawMotes(ImDrawList* dl, float s) {
    const Purse purse = purseAt(s);
    for (const Mote& mote : motes_) {
        if (mote.age < 0.0f) {
            continue;
        }
        const ImVec2 to = mote.pure ? purse.pureNox : purse.nox;
        const auto at = [&](float t) {
            t = std::clamp(t, 0.0f, 1.0f);
            t = t * t * (2.2f - 1.2f * t); // it hangs, then rushes home
            const float u = 1.0f - t;
            return mote.from * (u * u) + mote.bend * (2.0f * u * t) + to * (t * t);
        };
        const float t = mote.age / mote.life;
        const float a = sat(t * 6.0f);
        const ImU32 light = mote.pure ? kPure : kSoul;
        const ImU32 core = mote.pure ? kPureCore : kSoulCore;
        const float size = (mote.pure ? 1.5f : 1.0f) * s;
        for (int k = 9; k >= 1; --k) { // its tail
            const float back = 1.0f - static_cast<float>(k) / 10.0f;
            const float g = (3.0f + 6.0f * back) * size;
            image(dl, Art::Glow, at(t - 0.020f * static_cast<float>(k)), ImVec2{g, g}, withAlpha(light, 0.55f * a * back));
        }
        image(dl, Art::Glow, at(t), ImVec2{17.0f * size, 17.0f * size}, withAlpha(light, 0.85f * a));
        image(dl, Art::Glow, at(t), ImVec2{6.5f * size, 6.5f * size}, withAlpha(core, a));
    }
}

// --- Top centre: the wave, and titles ------------------------------------------------------------

void Hud::drawObjective(ImDrawList* dl, const HudModel& m, float s) {
    const float a = m.banner != nullptr ? 1.0f - sat(m.bannerAlpha * 1.6f) : 1.0f; // a title takes its place
    if (a <= 0.01f) {
        return;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float cx = vp->WorkPos.x + vp->WorkSize.x * 0.5f;
    const float y = vp->WorkPos.y + 14.0f * s;
    char label[64];
    ImU32 color = col::kBone;
    if (m.testEnemy) {
        std::snprintf(label, sizeof(label), "%s   /   F5 Restart   /   F6 Next", m.testEnemy);
    } else if (m.arenaCleared) {
        std::snprintf(label, sizeof(label), "THE GATE STANDS OPEN");
        color = col::kGold;
    } else if (m.wardens) {
        std::snprintf(label, sizeof(label), "%s", m.enraged ? "UNBOUND WARDEN  /  ENRAGED" : "THE UNBOUND WARDENS");
        color = m.enraged ? col::kBloodBright : col::kGold;
    } else if (m.boss != nullptr) {
        std::snprintf(label, sizeof(label), "%s", m.boss);
        std::transform(label, label + std::strlen(label), label, [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        color = m.enraged ? col::kBloodBright : col::kGold;
    } else if (m.stirring) {
        std::snprintf(label, sizeof(label), "SOMETHING STIRS");
        color = kSoulText;
    } else if (m.place != nullptr) {
        std::snprintf(label, sizeof(label), "%s", m.enemiesAlive > 0 && *m.place != '\0' ? m.place : m.goal);
    } else {
        std::snprintf(label, sizeof(label), "WAVE %d OF %d", m.wave, m.waveCount);
    }
    const float size = 14.0f * s;
    const ImVec2 ts = textSize(fonts().heading, size, label);
    image(dl, Art::Smoke, ImVec2{cx, y + 14.0f * s}, ImVec2{190.0f * s, 40.0f * s}, IM_COL32(6, 5, 8, static_cast<int>(135.0f * a)));
    textCentered(dl, fonts().heading, size, cx, y, withAlpha(color, a), label, 1.4f);
    image(dl, Art::Rule, ImVec2{cx, y + ts.y + 6.0f * s}, ImVec2{118.0f * s, 5.6f * s}, withAlpha(col::kBronze, 0.85f * a));

    if (m.wardens) {
        const float top = y + ts.y + 16.0f * s;
        const float width = std::min(vp->WorkSize.x * 0.19f, 230.0f * s);
        for (int i = 0; i < 2; ++i) {
            const float x = i == 0 ? cx - width - 8.0f * s : cx + 8.0f * s;
            const float hp = sat(m.wardenHp[i]);
            const float left = i == 0 ? x + (1.0f - hp) * width : x;
            const float bottom = top + 7.0f * s;
            dl->AddRectFilled({x - s, top - s}, {x + width + s, bottom + s}, withAlpha(col::kBronze, a));
            dl->AddRectFilled({x, top}, {x + width, bottom}, withAlpha(IM_COL32(23, 12, 14, 255), a));
            if (hp > 0.0f) {
                dl->AddRectFilled({left, top}, {left + hp * width, bottom}, withAlpha(col::kBloodBright, a));
                dl->AddLine({left, top}, {left + hp * width, top}, withAlpha(col::kGold, a * 0.8f), s);
            }
        }
        diamond(dl, {cx, top + 3.5f * s}, 4.0f * s, withAlpha(col::kGold, a));
        return;
    }

    if (m.boss != nullptr) {
        constexpr int kEyes = 11;
        const float top = y + ts.y + 16.0f * s;
        const float half = std::min(vp->WorkSize.x * 0.21f, 270.0f * s);
        const float hp = sat(m.bossHp);
        dl->AddRectFilled({cx - half - s, top - s}, {cx + half + s, top + 8.0f * s}, withAlpha(col::kBronze, a));
        dl->AddRectFilled({cx - half, top}, {cx + half, top + 7.0f * s}, withAlpha(IM_COL32(23, 12, 14, 255), a));
        if (hp > 0.0f) {
            dl->AddRectFilled({cx - half, top}, {cx - half + 2.0f * half * hp, top + 7.0f * s}, withAlpha(col::kBloodBright, a));
            dl->AddLine({cx - half, top}, {cx - half + 2.0f * half * hp, top}, withAlpha(col::kGold, a * 0.8f), s);
        }
        for (int i = 0; i < kEyes; ++i) { // one for each of her eyes
            const ImVec2 p{cx + 12.0f * s * (static_cast<float>(i) - 0.5f * (kEyes - 1)), top + 18.0f * s};
            diamond(dl, p, 4.0f * s, IM_COL32(0, 0, 0, static_cast<int>(170.0f * a)));
            diamond(dl, p, 2.9f * s, withAlpha(i < m.bossEyes ? IM_COL32(226, 214, 178, 255) : IM_COL32(74, 40, 42, 255), a));
        }
        return;
    }

    // One ember for each enemy; it goes out when they fall.
    if (m.arenaCleared || m.stirring || waveTotal_ <= 0 || (m.place != nullptr && m.enemiesAlive <= 0)) {
        return;
    }
    const float py = y + ts.y + 20.0f * s;
    if (waveTotal_ > 16) {
        char left[24];
        std::snprintf(left, sizeof(left), "%d LEFT", m.enemiesAlive);
        textCentered(dl, fonts().heading, 12.0f * s, cx, py - 6.0f * s, withAlpha(col::kBoneDim, a), left, 1.3f);
        return;
    }
    const float gap = 12.0f * s;
    const float x0 = cx - gap * 0.5f * static_cast<float>(waveTotal_ - 1);
    for (int i = 0; i < waveTotal_; ++i) {
        const ImVec2 p{x0 + gap * static_cast<float>(i), py};
        const bool alive = i < m.enemiesAlive;
        if (alive) {
            image(dl, Art::Glow, p, ImVec2{9.0f * s, 9.0f * s}, withAlpha(col::kBloodBright, 0.55f * a));
        }
        diamond(dl, p, 4.2f * s, IM_COL32(0, 0, 0, static_cast<int>(170.0f * a)));
        diamond(dl, p, 3.0f * s, withAlpha(alive ? IM_COL32(255, 112, 74, 255) : IM_COL32(74, 66, 64, 255), a));
    }
}

void Hud::drawBanner(ImDrawList* dl, const HudModel& m, float s) {
    if (m.banner == nullptr || m.bannerAlpha <= 0.01f) {
        return;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float cx = vp->WorkPos.x + vp->WorkSize.x * 0.5f;
    const float a = sat(m.bannerAlpha);
    const float size = (m.bannerScene ? 46.0f : 27.0f) * s;
    const float y = m.bannerScene ? vp->WorkPos.y + vp->WorkSize.y * m.bannerY : vp->WorkPos.y + 16.0f * s;
    const ImVec2 ts = textSize(fonts().title, size, m.banner);
    const float tracking = size * (0.05f + 0.05f * a); // the letters drift apart as they come
    const float width = ts.x + tracking * static_cast<float>(std::strlen(m.banner));

    // Ink smoke, wider than the words and drifting: no edge to see. Two sheets, so it never sits still.
    if (m.bannerShade > 0.0f) {
        const ImVec2 c{cx, y + ts.y * 0.85f};
        const float drift = std::sin(time_ * 0.35f) * 14.0f * s;
        image(dl, Art::Smoke, c + ImVec2{drift, 0.0f}, ImVec2{width * 0.98f, ts.y * 2.0f}, withAlpha(IM_COL32(6, 5, 8, 255), m.bannerShade * a));
        if (has(Art::Smoke)) {
            const ImVec2 h{width * 0.80f, ts.y * 1.6f};
            const ImVec2 at = c - ImVec2{drift * 1.4f, 0.0f};
            dl->AddImage(art_[static_cast<size_t>(Art::Smoke)], at - h, at + h, ImVec2{1.0f, 1.0f}, ImVec2{0.0f, 0.0f},
                         withAlpha(IM_COL32(6, 5, 8, 255), 0.8f * m.bannerShade * a));
        }
    }
    const ImU32 halo = m.bannerShade > 0.0f ? IM_COL32(8, 4, 5, 255) : IM_COL32(16, 44, 70, 255);
    spreadText(dl, fonts().title, size, cx, y, m.banner, tracking, a, m.bannerScene ? col::kBone : lerpColor(col::kBone, col::kGold, 0.18f), halo,
               size * 0.085f);
    const float ruleY = y + ts.y + size * 0.16f;
    image(dl, Art::Rule, ImVec2{cx, ruleY}, ImVec2{width * 0.42f * ease(a), size * 0.20f}, withAlpha(col::kBronze, 0.95f * a));
    if (m.bannerSub != nullptr && m.bannerSub[0] != '\0') {
        const float subSize = (m.bannerScene ? 24.0f : 14.5f) * s;
        const ImVec2 ss = textSize(fonts().body, subSize, m.bannerSub);
        const ImVec2 at{cx - ss.x * 0.5f, ruleY + size * 0.20f};
        for (int i = 0; i < 8; ++i) {
            dl->AddText(fonts().body, subSize, at + polar(static_cast<float>(i) * kPi / 4.0f, 1.6f * s), withAlpha(halo, 0.28f * a), m.bannerSub);
        }
        dl->AddText(fonts().body, subSize, at, withAlpha(col::kBone, 0.92f * a), m.bannerSub);
    }
}

// --- Middle: aim, enemies, numbers ---------------------------------------------------------------

void Hud::drawCrosshair(ImDrawList* dl, const HudModel& m, float s) {
    const ImVec2 c = ImGui::GetMainViewport()->GetCenter();
    const float gap = (4.0f + m.fireSpread * 7.0f) * s;
    const float len = 7.0f * s;
    const float t = std::max(1.0f, 1.6f * s);
    const ImU32 color = IM_COL32(238, 230, 214, 220);
    const ImU32 shadow = IM_COL32(0, 0, 0, 140);
    const ImVec2 dirs[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const ImVec2& d : dirs) {
        const ImVec2 a{c.x + d.x * gap, c.y + d.y * gap};
        const ImVec2 b{c.x + d.x * (gap + len), c.y + d.y * (gap + len)};
        dl->AddLine(ImVec2{a.x + 1, a.y + 1}, ImVec2{b.x + 1, b.y + 1}, shadow, t);
        dl->AddLine(a, b, color, t);
    }
    dl->AddCircleFilled(c, 1.6f * s, color);
    if (m.reloading) { // how long he is empty-handed, where he is looking
        arc(dl, c, 19.0f * s, 0.0f, 1.0f, IM_COL32(0, 0, 0, 70), 3.0f * s);
        arc(dl, c, 19.0f * s, 0.0f, m.reloadProgress, withAlpha(col::kEmber, 0.85f), 2.0f * s);
    }
    if (m.hitMarker > 0.0f) {
        const float hg = 6.0f * s;
        const float hl = 6.0f * s;
        const ImU32 hc = withAlpha(col::kEmber, m.hitMarker);
        const ImVec2 diag[4] = {{1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
        for (const ImVec2& d : diag) {
            dl->AddLine(ImVec2{c.x + d.x * hg, c.y + d.y * hg}, ImVec2{c.x + d.x * (hg + hl), c.y + d.y * (hg + hl)}, hc,
                        std::max(1.0f, 2.0f * s));
        }
    }
}

void Hud::drawEnemies(ImDrawList* dl, const HudModel& m, float s) {
    for (const EnemyMarker& e : m.enemies) {
        if (!e.aggroed && e.hpPct >= 0.999f) {
            continue; // unaware, unhurt enemies stay unlabelled
        }
        const float barW = 64.0f * s;
        const float barH = 5.0f * s;
        const ImVec2 min{e.screen.x - barW * 0.5f, e.screen.y - barH * 0.5f};
        const ImVec2 max{min.x + barW, min.y + barH};
        const ImU32 border = e.windingUp    ? lerpColor(col::kBorderDim, col::kGold, pulse(time_, 30.0f))
                             : e.finishable ? lerpColor(col::kEmberDeep, col::kEmber, pulse(time_, 7.5f))
                                            : withAlpha(col::kBorderDim, 0.9f);
        const ImU32 top = e.finishable ? lerpColor(col::kEmber, IM_COL32(255, 214, 140, 255), pulse(time_, 7.5f)) : IM_COL32(170, 110, 230, 255);
        const ImU32 bottom = e.finishable ? col::kEmberDeep : IM_COL32(78, 34, 120, 255);
        const float edge = std::max(1.0f, 1.2f * s);
        const ImVec2 out{4.0f * s, 0.0f}; // pointed ends, like the frames of his own bars
        const ImVec2 frame[6] = {min - ImVec2{0.0f, edge}, ImVec2{max.x, min.y - edge}, ImVec2{max.x, e.screen.y} + out, max + ImVec2{0.0f, edge},
                                 ImVec2{min.x, max.y + edge}, ImVec2{min.x, e.screen.y} - out};
        dl->AddConvexPolyFilled(frame, 6, IM_COL32(8, 6, 8, 225));
        const float fill = min.x + barW * sat(e.hpPct);
        dl->AddRectFilledMultiColor(min, ImVec2{fill, max.y}, top, top, bottom, bottom);
        dl->AddRectFilled(ImVec2{fill - std::min(1.6f * s, fill - min.x), min.y}, ImVec2{fill, max.y}, withAlpha(kWhite, 0.45f));
        dl->AddPolyline(frame, 6, border, ImDrawFlags_Closed, edge);
        if (e.aggroed) {
            const float size = (e.windingUp ? 26.0f : 20.0f) * s;
            const ImU32 c = e.windingUp ? col::kGold : col::kBloodBright;
            if (e.prompted) { // the button has the place over the bar
                textCentered(dl, fonts().heading, size, min.x - 15.0f * s, e.screen.y - size * 0.5f, c, "!", 1.5f);
            } else {
                textCentered(dl, fonts().heading, size, e.screen.x, min.y - size - 4.0f * s, c, "!", 1.5f);
            }
        }
    }
}

void Hud::drawFinisherPrompt(ImDrawList* dl, const HudModel& m, float s) {
    const float dt = ImGui::GetIO().DeltaTime;
    if (m.finisher.target >= 0) {
        if (m.finisher.target != prompt_.target) {
            promptShown_ = 0.0f;
        }
        prompt_ = m.finisher;
        promptShown_ = std::min(1.0f, promptShown_ + dt / 0.16f);
    } else {
        promptShown_ = std::max(0.0f, promptShown_ - dt / 0.10f);
        if (promptShown_ <= 0.0f) {
            prompt_.target = -1;
            return;
        }
    }
    const float shown = promptShown_;
    const float beat = pulse(time_, 7.5f);
    // It lands a little large, then breathes with the Imp's glow.
    const float k = s * (1.0f + 0.55f * (1.0f - shown) * (1.0f - shown) + 0.05f * beat);
    const ImVec2 c{prompt_.screen.x, prompt_.screen.y - 48.0f * s};

    softBlot(dl, c, 34.0f * k, 71, withAlpha(col::kVoid, 0.55f * shown), 4);
    softBlot(dl, c, 26.0f * k, 72, withAlpha(col::kEmberDeep, (0.20f + 0.18f * beat) * shown), 3);

    const ImU32 line = withAlpha(col::kBone, shown);
    const ImU32 lit = withAlpha(lerpColor(col::kEmber, IM_COL32(255, 226, 160, 255), beat), shown);
    if (prompt_.rightMouse) {
        const float w = 11.0f * k; // half sizes
        const float h = 16.0f * k;
        const float split = c.y - 2.0f * k;
        dl->AddRectFilled(ImVec2{c.x - w, c.y - h}, ImVec2{c.x + w, c.y + h}, withAlpha(IM_COL32(14, 11, 11, 255), 0.92f * shown), w);
        dl->AddRectFilled(ImVec2{c.x, c.y - h}, ImVec2{c.x + w, split}, lit, w, ImDrawFlags_RoundCornersTopRight);
        dl->AddRect(ImVec2{c.x - w, c.y - h}, ImVec2{c.x + w, c.y + h}, line, w, 0, 1.8f * k);
        dl->AddLine(ImVec2{c.x - w, split}, ImVec2{c.x + w, split}, line, 1.5f * k);
        dl->AddLine(ImVec2{c.x, c.y - h}, ImVec2{c.x, split}, line, 1.5f * k);
    } else {
        ImFont* font = fonts().bold;
        const float size = 17.0f * k;
        const ImVec2 ts = textSize(font, size, prompt_.key);
        const ImVec2 half{std::max(13.0f * k, ts.x * 0.5f + 7.0f * k), 13.0f * k};
        roughPanel(dl, ImVec2{c.x - half.x, c.y - half.y}, ImVec2{c.x + half.x, c.y + half.y}, 73, 0.7f * k, k,
                   withAlpha(IM_COL32(14, 11, 11, 255), 0.92f * shown), withAlpha(IM_COL32(14, 11, 11, 255), 0.92f * shown), lit, 2.0f * k);
        text(dl, font, size, ImVec2{c.x - ts.x * 0.5f, c.y - ts.y * 0.5f}, line, prompt_.key);
    }
    textCentered(dl, fonts().heading, 15.0f * k, c.x, c.y + 20.0f * k, line, "FINISH", 1.5f);
}

void Hud::drawPopups(ImDrawList* dl, const HudModel& m, float s) {
    for (const DamagePopup& p : m.popups) {
        const float t = p.lifetime > 0.0f ? std::clamp(p.age / p.lifetime, 0.0f, 1.0f) : 1.0f;
        const float alpha = t < 0.6f ? 1.0f : 1.0f - (t - 0.6f) / 0.4f;
        const float pop = 1.0f + 0.45f * (1.0f - std::min(p.age / 0.12f, 1.0f));
        // Presentation only: DoT ticks are small amounts; direct hits are >= ~50 (see BALANCE.md).
        float base = 21.0f;
        ImU32 c = IM_COL32(255, 204, 120, 255);
        if (p.amount >= 80.0f) {
            base = 27.0f;
            c = IM_COL32(255, 236, 196, 255);
        } else if (p.amount < 20.0f) {
            base = 15.0f;
            c = IM_COL32(255, 128, 56, 255);
        }
        if (p.heal) {
            base = 25.0f;
            c = col::kGold;
        }
        char label[16];
        std::snprintf(label, sizeof(label), p.heal ? "+%.0f" : "%.0f", p.amount);
        const float size = base * pop * s;
        const ImVec2 ts = textSize(fonts().bold, size, label);
        const ImVec2 pos{p.screen.x - ts.x * 0.5f, p.screen.y - ts.y * 0.5f};
        const ImU32 outline = withAlpha(IM_COL32(20, 6, 4, 255), alpha);
        const float o = std::max(1.0f, 1.4f * s);
        const ImVec2 offs[4] = {{o, 0}, {-o, 0}, {0, o}, {0, -o}};
        for (const ImVec2& d : offs) {
            dl->AddText(fonts().bold, size, ImVec2{pos.x + d.x, pos.y + d.y}, outline, label);
        }
        dl->AddText(fonts().bold, size, pos, withAlpha(c, alpha), label);
    }
}

void Hud::drawScreenEffects(ImDrawList* dl, const HudModel& m, float s) {
    (void)s;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 min = vp->WorkPos;
    const ImVec2 max{vp->WorkPos.x + vp->WorkSize.x, vp->WorkPos.y + vp->WorkSize.y};

    // Constant subtle edge darkening frames the play space.
    vignette(dl, min, max, IM_COL32(0, 0, 0, 255), 0.35f, 0.22f);

    const float hpRatio = m.maxHp > 0.0f ? std::clamp(m.hp / m.maxHp, 0.0f, 1.0f) : 0.0f;
    float intensity = m.damageFlash * (0.35f + (1.0f - hpRatio) * 0.45f);
    if (hpRatio <= kLowHpThreshold && m.hp > 0.0f) {
        const float low = 1.0f - hpRatio / kLowHpThreshold;
        intensity = std::max(intensity, (0.22f + low * 0.33f) * (0.75f + 0.25f * pulse(time_, 5.0f)));
    }
    vignette(dl, min, max, IM_COL32(150, 8, 10, 255), std::min(intensity, 0.85f), 0.3f);
    if (m.slowed) {
        vignette(dl, min, max, col::kInkDeep, 0.35f, 0.18f);
    }
}

} // namespace nine::ui
