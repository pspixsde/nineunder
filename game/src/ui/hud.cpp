#include "ui/hud.hpp"

#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace nine::ui {
namespace {

constexpr float kLowHpThreshold = 0.25f;

[[nodiscard]] float pulse(float time, float speed) {
    return 0.5f + 0.5f * std::sin(time * speed);
}

void keyBadge(ImDrawList* dl, ImVec2 centerTop, const char* key, float s) {
    ImFont* font = fonts().semibold;
    const float size = 11.0f * s;
    const ImVec2 ts = textSize(font, size, key);
    const float padX = 5.0f * s;
    const float h = ts.y + 3.0f * s;
    const ImVec2 min{centerTop.x - ts.x * 0.5f - padX, centerTop.y};
    const ImVec2 max{centerTop.x + ts.x * 0.5f + padX, centerTop.y + h};
    unsigned int seed = 7u;
    for (const char* p = key; *p != '\0'; ++p) {
        seed = (seed * 31u + static_cast<unsigned char>(*p)) & 0xFFFFu;
    }
    roughPanel(dl, min, max, static_cast<int>(seed), 0.7f * s, s, IM_COL32(12, 9, 9, 240), IM_COL32(12, 9, 9, 240),
               col::kBorderDim, std::max(1.0f, s));
    text(dl, font, size, ImVec2{min.x + padX, min.y + 1.5f * s}, col::kBone, key, 0.0f);
}

} // namespace

void Hud::draw(const HudModel& m, float s) {
    const float dt = ImGui::GetIO().DeltaTime;
    time_ += dt;

    if (!initialized_) {
        chipHp_ = m.hp;
        lastHp_ = m.hp;
        chipDelay_ = 0.0f;
        readyFlash_.fill(0.0f);
        for (size_t i = 0; i < m.abilities.size(); ++i) {
            wasCooling_[i] = m.abilities[i].cooldown > 0.0f;
        }
        initialized_ = true;
    }
    if (m.hp < lastHp_) {
        chipDelay_ = 0.45f;
        dripAge_ = 0.0f;
    }
    dripAge_ = std::min(1.0f, dripAge_ + dt / 1.1f);
    if (m.hp >= chipHp_) {
        chipHp_ = m.hp;
    } else if (chipDelay_ > 0.0f) {
        chipDelay_ -= dt;
    } else {
        chipHp_ = std::max(m.hp, chipHp_ - m.maxHp * 0.6f * dt);
    }
    healGlow_ = m.hp > lastHp_ + 0.01f ? 1.0f : std::max(0.0f, healGlow_ - dt * 1.4f);
    lastHp_ = m.hp;

    for (size_t i = 0; i < m.abilities.size(); ++i) {
        const bool cooling = m.abilities[i].cooldown > 0.0f;
        if (wasCooling_[i] && !cooling) {
            readyFlash_[i] = 1.0f;
        }
        wasCooling_[i] = cooling;
        readyFlash_[i] = std::max(0.0f, readyFlash_[i] - dt * 2.5f);
    }

    // Madness: low HP, ink and fresh wounds make the frames sway and the text bleed.
    const float hpRatio = m.maxHp > 0.0f ? std::clamp(m.hp / m.maxHp, 0.0f, 1.0f) : 0.0f;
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
    drawEnemies(dl, m, s);
    drawPopups(dl, m, s);
    drawFinisherPrompt(dl, m, s);
    drawCrosshair(dl, m, s);
    if (!m.skillTreeOpen) {
        drawObjective(dl, m, s); // the skill tree panel occupies the top centre
        drawBanner(dl, m, s);
        drawLevelToast(dl, m, s);
    }
    drawCurrencies(dl, m, s);
    drawVitals(dl, m, s);
    drawAbilities(dl, m, s);

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    char fpsLabel[32];
    std::snprintf(fpsLabel, sizeof(fpsLabel), "%.0f FPS", m.fps);
    const ImVec2 fs = textSize(fonts().body, 12.0f * s, fpsLabel);
    text(dl, fonts().body, 12.0f * s, ImVec2{vp->WorkPos.x + vp->WorkSize.x - fs.x - 14.0f * s, vp->WorkPos.y + 10.0f * s},
         withAlpha(col::kBoneDim, 0.8f), fpsLabel);
    setMadness(0.0f); // menus drawn after the HUD stay steady
}

void Hud::drawVitals(ImDrawList* dl, const HudModel& m, float s) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float pad = 30.0f * s;
    const float barW = 300.0f * s;
    const float barH = 15.0f * s;
    const ImVec2 barMin{vp->WorkPos.x + pad + 12.0f * s, vp->WorkPos.y + vp->WorkSize.y - pad - barH};
    const ImVec2 barMax{barMin.x + barW, barMin.y + barH};
    const float hpPct = m.maxHp > 0.0f ? m.hp / m.maxHp : 0.0f;
    const float chipPct = m.maxHp > 0.0f ? chipHp_ / m.maxHp : 0.0f;
    const bool low = hpPct <= kLowHpThreshold && m.hp > 0.0f;

    ImU32 border = col::kBronze;
    if (low) {
        border = lerpColor(col::kBronze, col::kBloodBright, pulse(time_, 7.0f));
    }
    if (healGlow_ > 0.0f) { // HP coming in: the bar burns
        softShade(dl, ImVec2{(barMin.x + barMax.x) * 0.5f, (barMin.y + barMax.y) * 0.5f}, ImVec2{barW * 0.62f, barH * 2.6f},
                  withAlpha(col::kEmber, 0.30f * healGlow_));
        border = lerpColor(border, col::kGold, healGlow_);
    }
    tornBar(dl, barMin, barMax, hpPct, chipPct, lerpColor(IM_COL32(214, 52, 44, 255), IM_COL32(255, 176, 74, 255), healGlow_),
            lerpColor(IM_COL32(118, 14, 20, 255), IM_COL32(214, 70, 22, 255), healGlow_), border, s, 11,
            dripAge_ < 1.0f ? dripAge_ + 0.001f : 0.0f);

    if (m.barrierPct > 0.0f) {
        const float bh = 4.0f * s;
        const ImVec2 bMin{barMin.x, barMin.y - bh - 4.0f * s};
        const ImVec2 bMax{barMin.x + barW * std::clamp(m.barrierPct, 0.0f, 1.0f), bMin.y + bh};
        roughPanel(dl, ImVec2{bMin.x - 2.0f, bMin.y - 2.0f}, ImVec2{bMax.x + 2.0f, bMax.y + 2.0f}, 14, 0.6f * s, s,
                   withAlpha(col::kEmber, 0.25f), withAlpha(col::kEmber, 0.25f));
        roughPanel(dl, bMin, bMax, 13, 0.4f * s, s, col::kGold, col::kEmber);
    }

    // XP: a thin ember seam under the HP bar, the level at its right end (PLAYTEST #18).
    {
        const float xh = 5.0f * s;
        const ImVec2 xMin{barMin.x, barMax.y + 8.0f * s};
        const ImVec2 xMax{barMax.x, xMin.y + xh};
        const float pct = m.xpNext > 0 ? std::clamp(static_cast<float>(m.xp) / static_cast<float>(m.xpNext), 0.0f, 1.0f)
                                       : 0.0f;
        roughPanel(dl, xMin, xMax, 17, 0.4f * s, s, IM_COL32(14, 10, 9, 230), IM_COL32(14, 10, 9, 230),
                   withAlpha(col::kBorderDim, 0.8f), std::max(1.0f, 0.8f * s));
        if (pct > 0.0f) {
            const ImVec2 fMax{xMin.x + (xMax.x - xMin.x) * pct, xMax.y};
            const float fresh = m.levelToast > 0 ? 1.0f - std::min(1.0f, m.levelToastAge / 1.2f) : 0.0f;
            roughPanel(dl, xMin, fMax, 18, 0.3f * s, s, lerpColor(col::kGold, IM_COL32(255, 240, 200, 255), fresh),
                       col::kEmberDeep);
        }
        char lv[16];
        std::snprintf(lv, sizeof(lv), "LV %d", m.level);
        const float lvSize = 13.0f * s;
        const ImVec2 ls = textSize(fonts().heading, lvSize, lv);
        text(dl, fonts().heading, lvSize, ImVec2{xMax.x + 8.0f * s, (xMin.y + xMax.y - ls.y) * 0.5f},
             m.levelToast > 0 ? lerpColor(col::kGold, col::kBone, pulse(time_, 6.0f)) : col::kBoneDim, lv);
    }

    // Label row: "VITAE" left, numbers right.
    const float labelY = barMin.y - 24.0f * s;
    text(dl, fonts().heading, 14.0f * s, ImVec2{barMin.x, labelY}, col::kBoneDim, "VITAE");
    char hpLabel[32];
    std::snprintf(hpLabel, sizeof(hpLabel), "%.0f / %.0f", m.hp, m.maxHp);
    const ImVec2 hs = textSize(fonts().semibold, 14.0f * s, hpLabel);
    text(dl, fonts().semibold, 14.0f * s, ImVec2{barMax.x - hs.x, labelY}, low ? col::kBloodBright : col::kBone, hpLabel);

    // Ammo: ember diamonds above the label row.
    const float pipR = 6.5f * s;
    const float pipGap = 21.0f * s;
    const float pipY = labelY - 16.0f * s;
    for (int i = 0; i < m.clipSize; ++i) {
        const ImVec2 c{barMin.x + pipR + static_cast<float>(i) * pipGap, pipY};
        float fill = 0.0f;
        if (m.reloading) {
            const float slot = m.reloadProgress * static_cast<float>(m.clipSize) - static_cast<float>(i);
            fill = std::clamp(slot, 0.0f, 1.0f);
        } else {
            fill = i < m.shotsLeft ? 1.0f : 0.0f;
        }
        // Coals, not gems: each pip is a lumpy ember blob with its own shape.
        const int seed = 40 + i * 5;
        if (fill >= 1.0f) {
            softBlot(dl, c, pipR * 1.7f, seed, withAlpha(col::kEmberDeep, 0.4f), 3);
            inkBlot(dl, c, pipR, seed + 1, col::kEmber, 0.22f, false);
            inkBlot(dl, c, pipR * 0.45f, seed + 2, IM_COL32(255, 222, 160, 255), 0.25f, false);
        } else {
            inkBlot(dl, c, pipR, seed + 1, IM_COL32(20, 14, 12, 230), 0.22f, false);
            if (fill > 0.0f) {
                inkBlot(dl, c, pipR * fill, seed + 1, withAlpha(col::kEmber, 0.75f), 0.22f, false);
            }
            inkBlot(dl, c, pipR, seed + 1, 0, 0.22f, false, col::kAsh, std::max(1.0f, s));
        }
    }
    const float tagX = barMin.x + static_cast<float>(m.clipSize) * pipGap + 6.0f * s;
    if (m.reloading) {
        text(dl, fonts().heading, 12.0f * s, ImVec2{tagX, pipY - 8.0f * s},
             withAlpha(col::kEmber, 0.55f + 0.45f * pulse(time_, 9.0f)), "RELOADING");
    } else if (m.slowed) {
        text(dl, fonts().heading, 12.0f * s, ImVec2{tagX, pipY - 8.0f * s}, col::kInk, "MIRED IN INK");
    }
}

void Hud::drawAbilities(ImDrawList* dl, const HudModel& m, float s) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float pad = 30.0f * s;
    const float small = 60.0f * s;
    const float big = 80.0f * s;
    const float gap = 14.0f * s;
    const float badge = 18.0f * s; // key badge sits below the slot so it never covers the art
    const float totalW = small * 3.0f + gap * 3.0f + big;
    const float baseX = vp->WorkPos.x + vp->WorkSize.x - pad - totalW;
    const float bottom = vp->WorkPos.y + vp->WorkSize.y - pad - badge - 4.0f * s;

    for (size_t i = 0; i < m.abilities.size(); ++i) {
        const AbilitySlot& slot = m.abilities[i];
        const bool ult = i == 3;
        const float size = ult ? big : small;
        const float x = baseX + static_cast<float>(i) * (small + gap);
        const ImVec2 min{x, bottom - size};
        const ImVec2 max{x + size, bottom};
        const bool cooling = slot.cooldown > 0.0f && slot.cooldownMax > 0.0f;
        const bool active = slot.active > 0.0f;
        const int seed = 101 + static_cast<int>(i) * 17;

        // Each slot is an irregular stone shard; the icon is mapped onto it, not a square.
        static ImVector<ImVec2> shard;
        static ImVector<ImVec2> inner;
        static ImVector<ImVec2> scratch;
        static ImVector<ImVec2> scratch2;
        shardPoints(shard, min, max, seed);
        const ImVec2 c = polygonCentroid(shard);
        const float inset = 3.0f * s;
        scalePolygon(shard, c, 1.0f - inset / (size * 0.5f), inner);

        if (active) {
            const float glow = 0.35f + 0.35f * pulse(time_, 8.0f);
            scalePolygon(shard, c, 1.0f + 12.0f * s / size, scratch);
            dl->AddConvexPolyFilled(scratch.Data, scratch.Size, withAlpha(col::kEmberDeep, glow * 0.5f));
        } else if (!cooling) {
            // Ready: embers smoulder under the shard.
            const float glow = 0.35f + 0.15f * pulse(time_, 2.0f + 0.3f * static_cast<float>(i));
            softBlot(dl, ImVec2{c.x, c.y + size * 0.08f}, size * 0.66f, seed, withAlpha(col::kEmberDeep, glow));
        }
        if (readyFlash_[i] > 0.0f) {
            const float f = readyFlash_[i];
            scalePolygon(shard, c, 1.0f + (1.0f - f) * 16.0f * s / size, scratch);
            dl->AddPolyline(scratch.Data, scratch.Size, withAlpha(col::kGold, f), ImDrawFlags_Closed, 2.0f * s);
        }

        dl->AddConvexPolyFilled(shard.Data, shard.Size, col::kPanel);
        if (slot.hasIcon) {
            const ImU32 tint = cooling && !active ? IM_COL32(170, 160, 150, 255) : IM_COL32(255, 255, 255, 255);
            imagePolygon(dl, slot.icon, inner, min, max, tint);
        }
        if (cooling && !active) {
            radialCooldown(dl, inner, c, slot.cooldown / slot.cooldownMax, IM_COL32(4, 3, 4, 140));
            char cd[16];
            if (slot.cooldown >= 1.0f) {
                std::snprintf(cd, sizeof(cd), "%.0f", std::ceil(slot.cooldown));
            } else {
                std::snprintf(cd, sizeof(cd), "%.1f", slot.cooldown);
            }
            const float fsz = (ult ? 24.0f : 20.0f) * s;
            const ImVec2 ts = textSize(fonts().bold, fsz, cd);
            text(dl, fonts().bold, fsz, ImVec2{(min.x + max.x - ts.x) * 0.5f, (min.y + max.y - ts.y) * 0.5f}, col::kBone,
                 cd, 1.5f);
        }
        if (active && slot.activeMax > 0.0f) {
            // Remaining active time: an ember band along the shard's bottom edge.
            const float pct = std::clamp(slot.active / slot.activeMax, 0.0f, 1.0f);
            clipConvex(inner, ImVec2{0.0f, max.y - inset - 5.0f * s}, ImVec2{0.0f, 1.0f}, scratch);
            clipConvex(scratch, ImVec2{min.x + inset + (size - 2.0f * inset) * pct, 0.0f}, ImVec2{-1.0f, 0.0f},
                       scratch2);
            if (scratch2.Size >= 3) {
                dl->AddConvexPolyFilled(scratch2.Data, scratch2.Size, col::kEmber);
            }
        }

        ImU32 border = ult ? lerpColor(col::kBronze, col::kInk, 0.45f) : col::kBorderDim;
        if (!cooling) {
            border = ult ? col::kGold : col::kBronze;
        }
        if (active) {
            border = col::kEmber;
        }
        border = lerpColor(border, col::kGold, readyFlash_[i]);
        roughPolyline(dl, shard.Data, shard.Size, true, seed, 0.0f, 1000.0f, IM_COL32(0, 0, 0, 170),
                      std::max(1.0f, 3.2f * s));
        roughPolyline(dl, shard.Data, shard.Size, true, seed, 0.9f * s, 6.0f * s, border,
                      std::max(1.0f, (ult ? 2.0f : 1.5f) * s));
        keyBadge(dl, ImVec2{(min.x + max.x) * 0.5f, max.y + 4.0f * s}, slot.key, s);

        // Charges (Twin Flow): coals along the top edge, lit for each ready charge.
        if (slot.chargesMax > 1) {
            const float r = 4.5f * s;
            const float gapC = 12.0f * s;
            const float x0 = (min.x + max.x) * 0.5f - gapC * 0.5f * static_cast<float>(slot.chargesMax - 1);
            for (int k = 0; k < slot.chargesMax; ++k) {
                const ImVec2 cc{x0 + gapC * static_cast<float>(k), min.y - 7.0f * s};
                const bool lit = k < slot.charges;
                if (lit) {
                    softBlot(dl, cc, r * 2.0f, seed + k, withAlpha(col::kEmberDeep, 0.5f), 3);
                }
                inkBlot(dl, cc, r, seed + 7 + k, lit ? col::kEmber : IM_COL32(20, 14, 12, 230), 0.22f, false,
                        lit ? col::kGold : col::kAsh, std::max(1.0f, s));
            }
        }
    }
}

void Hud::drawCurrencies(ImDrawList* dl, const HudModel& m, float s) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float pad = 22.0f * s;
    const float chipW = 132.0f * s;
    const float chipH = 38.0f * s;
    const float gap = 10.0f * s;

    struct Entry {
        const char* label;
        int value;
        ImU32 gem;
    };
    const Entry entries[2] = {{"NOX", m.nox, col::kInk}, {"PURE NOX", m.pureNox, col::kGold}};
    for (int i = 0; i < 2; ++i) {
        const ImVec2 min{vp->WorkPos.x + pad + static_cast<float>(i) * (chipW + gap), vp->WorkPos.y + pad};
        const ImVec2 max{min.x + chipW, min.y + chipH};
        roughPanel(dl, min, max, 200 + i, 1.6f * s, s, col::kPanelHi, col::kPanel, col::kBorderDim,
                   std::max(1.0f, s));
        crackLines(dl, min, max, 300 + i, 1, IM_COL32(0, 0, 0, 140), s);
        const ImVec2 gemC{min.x + 18.0f * s, (min.y + max.y) * 0.5f};
        // Wax seal: a lumpy dark blot with the gem pressed into it.
        inkBlot(dl, gemC, 10.5f * s, 210 + i, lerpColor(entries[i].gem, IM_COL32(0, 0, 0, 255), 0.6f), 0.18f, true);
        diamond(dl, gemC, 6.0f * s, entries[i].gem);
        diamond(dl, ImVec2{gemC.x - 1.5f * s, gemC.y - 2.0f * s}, 2.2f * s, IM_COL32(255, 255, 255, 170));
        char value[16];
        std::snprintf(value, sizeof(value), "%d", entries[i].value);
        text(dl, fonts().bold, 19.0f * s, ImVec2{min.x + 34.0f * s, min.y + 8.0f * s}, col::kBone, value);
        const ImVec2 vs = textSize(fonts().bold, 19.0f * s, value);
        text(dl, fonts().heading, 11.0f * s, ImVec2{min.x + 40.0f * s + vs.x, min.y + 14.0f * s}, col::kBoneDim,
             entries[i].label);
    }

    // Skill tree hint. It glows when a node can be bought (PLAYTEST #19): a slow ember breath
    // for a minor, a faster gold pulse with a ring and "MAJOR" when a major is in reach.
    const float hintY = vp->WorkPos.y + pad + chipH + 10.0f * s;
    const float hintX = vp->WorkPos.x + pad;
    const char* key = m.skillTreeKey;
    ImFont* kf = fonts().semibold;
    const ImVec2 ks = textSize(kf, 11.0f * s, key);
    const bool major = m.majorsAffordable > 0 && !m.skillTreeOpen;
    const bool minor = m.skillsAffordable > 0 && !m.skillTreeOpen;
    char label[32];
    if (major) {
        std::snprintf(label, sizeof(label), "SKILLS  \xC2\xB7  MAJOR");
    } else if (minor) {
        std::snprintf(label, sizeof(label), "SKILLS  +%d", m.skillsAffordable);
    } else {
        std::snprintf(label, sizeof(label), "SKILLS");
    }
    const float labelSize = 12.0f * s;
    const ImVec2 labelPos{hintX + ks.x + 18.0f * s, hintY + 1.0f * s};
    const ImVec2 ls = textSize(fonts().heading, labelSize, label);
    const ImVec2 badgeC{hintX + ks.x * 0.5f + 5.0f * s, hintY + ks.y * 0.5f + 1.5f * s};
    ImU32 labelColor = m.skillTreeOpen ? col::kEmber : col::kBoneDim;
    if (major || minor) {
        const float p = major ? pulse(time_, 5.5f) : pulse(time_, 2.2f);
        const ImU32 glow = major ? col::kGold : col::kEmber;
        // A low glow along the whole hint (a row of small blots, so it doesn't wash over the chips).
        const float glowR = 13.0f * s;
        const ImU32 band = withAlpha(major ? IM_COL32(150, 92, 20, 255) : col::kEmberDeep, (major ? 0.30f : 0.12f) + (major ? 0.2f : 0.12f) * p);
        int seed = 530;
        for (float x = hintX + glowR * 0.5f; x <= labelPos.x + ls.x - glowR * 0.5f; x += glowR * 0.9f) {
            softBlot(dl, ImVec2{x, badgeC.y}, glowR, seed++, band, 2);
        }
        softBlot(dl, badgeC, (major ? 17.0f : 13.0f) * s, 521, withAlpha(glow, (major ? 0.22f : 0.12f) + 0.2f * p), 3);
        if (major) {
            // A ring breathing out from the key, so a major in reach reads from the corner of the eye.
            const float ringT = std::fmod(time_ * 0.9f, 1.0f);
            dl->AddCircle(badgeC, (12.0f + 14.0f * ringT) * s, withAlpha(col::kGold, 0.55f * (1.0f - ringT)), 32,
                          std::max(1.0f, 1.6f * s));
        }
        labelColor = major ? lerpColor(col::kGold, IM_COL32(255, 244, 214, 255), 0.5f * p)
                           : lerpColor(col::kEmber, col::kBone, 0.15f * p);
    }
    keyBadge(dl, ImVec2{badgeC.x, hintY}, key, s);
    if (major) {
        glowText(dl, fonts().heading, labelSize, labelPos, labelColor, withAlpha(col::kGold, 0.35f), 3.0f * s, label);
    } else {
        text(dl, fonts().heading, labelSize, labelPos, labelColor, label);
    }
}

void Hud::drawObjective(ImDrawList* dl, const HudModel& m, float s) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float cx = vp->WorkPos.x + vp->WorkSize.x * 0.5f;
    const float y = vp->WorkPos.y + 20.0f * s;
    char label[64];
    ImU32 color = col::kBone;
    if (m.arenaCleared) {
        std::snprintf(label, sizeof(label), "THE GATE STANDS OPEN");
        color = col::kGold;
    } else if (m.inkStirring) {
        std::snprintf(label, sizeof(label), "WAVE %d/%d  \xC2\xB7  THE INK STIRS", m.wave, m.waveCount);
        color = col::kInk;
    } else {
        std::snprintf(label, sizeof(label), "WAVE %d/%d  \xC2\xB7  ENEMIES %d", m.wave, m.waveCount, m.enemiesAlive);
    }
    textCentered(dl, fonts().heading, 17.0f * s, cx, y, color, label, 1.5f);
    ornamentRule(dl, ImVec2{cx, y + 28.0f * s}, 220.0f * s, withAlpha(col::kBronze, 0.85f), s);
}

void Hud::drawBanner(ImDrawList* dl, const HudModel& m, float s) {
    if (m.banner == nullptr || m.bannerAlpha <= 0.01f) {
        return;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float cx = vp->WorkPos.x + vp->WorkSize.x * 0.5f;
    const float y = vp->WorkPos.y + vp->WorkSize.y * m.bannerY;
    const float a = std::clamp(m.bannerAlpha, 0.0f, 1.0f);

    softShade(dl, ImVec2{cx, y + 34.0f * s}, ImVec2{(m.bannerScene ? 560.0f : 420.0f) * s, (m.bannerScene ? 130.0f : 120.0f) * s},
              withAlpha(col::kVoid, m.bannerShade * a));
    const float size = (m.bannerScene ? 52.0f : 44.0f) * s;
    const ImVec2 ts = textSize(fonts().title, size, m.banner);
    glowText(dl, fonts().title, size, ImVec2{cx - ts.x * 0.5f, y}, withAlpha(col::kBone, a),
             m.bannerShade > 0.0f ? withAlpha(col::kEmberDeep, 0.5f * a) : IM_COL32(16, 44, 70, static_cast<int>(255.0f * a)), 6.0f * s, m.banner);
    ornamentRule(dl, ImVec2{cx, y + ts.y + 12.0f * s}, 360.0f * s, withAlpha(col::kBronze, 0.9f * a), s);
    if (m.bannerSub != nullptr && m.bannerSub[0] != '\0') {
        textCentered(dl, fonts().heading, (m.bannerScene ? 24.0f : 19.0f) * s, cx, y + ts.y + 26.0f * s,
                     withAlpha(m.bannerScene ? col::kBone : col::kBoneDim, a),
                     m.bannerSub, 1.5f);
    }
}

void Hud::drawLevelToast(ImDrawList* dl, const HudModel& m, float s) {
    // Bottom centre (below his feet, between the vitals and the abilities), apart from the wave
    // banner: the kill that ends a wave is often the one that fills a level, so both show at once.
    if (m.levelToast <= 0 || m.levelToastAlpha <= 0.01f) {
        return;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float cx = vp->WorkPos.x + vp->WorkSize.x * 0.5f;
    const float y = vp->WorkPos.y + vp->WorkSize.y - 118.0f * s;
    const float a = std::clamp(m.levelToastAlpha, 0.0f, 1.0f);
    const float pop = 1.0f + 0.18f * (1.0f - std::min(1.0f, m.levelToastAge / 0.18f));

    softShade(dl, ImVec2{cx, y + 32.0f * s}, ImVec2{330.0f * s, 100.0f * s}, withAlpha(col::kVoid, 0.55f * a));
    char title[24];
    std::snprintf(title, sizeof(title), "LEVEL %d", m.levelToast);
    const float size = 34.0f * s * pop;
    const ImVec2 ts = textSize(fonts().title, size, title);
    glowText(dl, fonts().title, size, ImVec2{cx - ts.x * 0.5f, y}, withAlpha(col::kGold, a),
             withAlpha(col::kEmberDeep, 0.6f * a), 7.0f * s, title);
    ornamentRule(dl, ImVec2{cx, y + ts.y + 8.0f * s}, 260.0f * s, withAlpha(col::kEmber, 0.9f * a), s);
    if (m.levelToastSub != nullptr) {
        textCentered(dl, fonts().heading, 15.0f * s, cx, y + ts.y + 20.0f * s, withAlpha(col::kBone, a), m.levelToastSub,
                     1.5f);
    }
}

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
    int index = 0;
    for (const EnemyMarker& e : m.enemies) {
        const int seed = 500 + 7 * index++;
        if (!e.aggroed && e.hpPct >= 0.999f) {
            continue; // unaware, unhurt enemies stay unlabelled
        }
        const float barW = 64.0f * s;
        const float barH = 6.0f * s;
        const ImVec2 min{e.screen.x - barW * 0.5f, e.screen.y - barH * 0.5f};
        const ImVec2 max{min.x + barW, min.y + barH};
        const ImU32 border = e.windingUp    ? lerpColor(col::kBorderDim, col::kGold, pulse(time_, 30.0f))
                             : e.finishable ? lerpColor(col::kEmberDeep, col::kEmber, pulse(time_, 7.5f))
                                            : withAlpha(col::kBorderDim, 0.9f);
        const ImU32 top = e.finishable ? lerpColor(col::kEmber, IM_COL32(255, 214, 140, 255), pulse(time_, 7.5f)) : IM_COL32(170, 110, 230, 255);
        const ImU32 bottom = e.finishable ? col::kEmberDeep : IM_COL32(78, 34, 120, 255);
        tornBar(dl, min, max, e.hpPct, e.hpPct, top, bottom, border, s * 0.7f, seed);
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
