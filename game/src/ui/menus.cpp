#include "ui/menus.hpp"

#include "ui/theme.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <vector>

namespace nine::ui {
namespace {

constexpr ImGuiWindowFlags kOverlayFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                           ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                                           ImGuiWindowFlags_NoBringToFrontOnFocus;

struct Screen {
    ImVec2 min;
    ImVec2 max;
    [[nodiscard]] float w() const { return max.x - min.x; }
    [[nodiscard]] float h() const { return max.y - min.y; }
};

[[nodiscard]] Screen screen() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    return {vp->WorkPos, ImVec2{vp->WorkPos.x + vp->WorkSize.x, vp->WorkPos.y + vp->WorkSize.y}};
}

/// Drifting embers rising from the bottom of the screen.
void drawEmbers(ImDrawList* dl, const Screen& sc, float time, float s, int count) {
    for (int i = 0; i < count; ++i) {
        const float speed = (18.0f + 40.0f * hash01(i, 1)) * s;
        const float span = sc.h() * 1.15f;
        const float travel = std::fmod(time * speed + hash01(i, 2) * span, span);
        const float y = sc.max.y + 10.0f * s - travel;
        const float x = sc.min.x + hash01(i, 3) * sc.w() + std::sin(time * (0.4f + hash01(i, 4)) + 6.0f * hash01(i, 5)) *
                                                                  24.0f * s;
        const float life = travel / span;
        const float alpha = std::clamp(std::min(life * 6.0f, (1.0f - life) * 2.5f), 0.0f, 1.0f) *
                            (0.35f + 0.65f * hash01(i, 6));
        const float r = (0.8f + 1.8f * hash01(i, 7)) * s;
        dl->AddCircleFilled(ImVec2{x, y}, r * 3.2f, withAlpha(col::kEmberDeep, 0.12f * alpha));
        dl->AddCircleFilled(ImVec2{x, y}, r, withAlpha(IM_COL32(255, 190, 110, 255), alpha));
    }
}

void dimBackdrop(ImDrawList* dl, const Screen& sc, float alpha) {
    dl->AddRectFilled(sc.min, sc.max, withAlpha(IM_COL32(4, 3, 4, 255), alpha));
    vignette(dl, sc.min, sc.max, IM_COL32(0, 0, 0, 255), 0.7f, 0.3f);
}

/// Opens a borderless, backgroundless window covering `min..max` for widget layout.
void beginOverlayWindow(const char* id, ImVec2 min, ImVec2 size) {
    ImGui::SetNextWindowPos(min, ImGuiCond_Always);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    ImGui::Begin(id, nullptr, kOverlayFlags);
}

} // namespace

MainMenuAction drawMainMenu(float s, float time) {
    MainMenuAction action = MainMenuAction::None;
    const Screen sc = screen();
    ImDrawList* bg = ImGui::GetBackgroundDrawList();

    // Darken the left side for the title + menu column; keep the arena visible on the right.
    const float shadeW = sc.w() * 0.62f;
    bg->AddRectFilledMultiColor(sc.min, ImVec2{sc.min.x + shadeW, sc.max.y}, IM_COL32(5, 4, 5, 235),
                                IM_COL32(5, 4, 5, 0), IM_COL32(5, 4, 5, 0), IM_COL32(5, 4, 5, 235));
    bg->AddRectFilledMultiColor(ImVec2{sc.min.x, sc.max.y - sc.h() * 0.35f}, sc.max, IM_COL32(20, 6, 4, 0),
                                IM_COL32(20, 6, 4, 0), IM_COL32(30, 8, 4, 170), IM_COL32(30, 8, 4, 170));
    vignette(bg, sc.min, sc.max, IM_COL32(0, 0, 0, 255), 0.75f, 0.3f);
    drawEmbers(bg, sc, time, s, 56);

    const float left = sc.min.x + sc.w() * 0.08f;
    const float titleSize = 78.0f * s;
    const float titleY = sc.min.y + sc.h() * 0.2f;
    const char* title = "NINE UNDER";
    const ImVec2 titleDim = textSize(fonts().title, titleSize, title);
    const float flicker = 0.85f + 0.15f * std::sin(time * 2.3f) * std::sin(time * 3.7f + 1.0f);
    glowText(bg, fonts().title, titleSize, ImVec2{left, titleY}, col::kBone, withAlpha(col::kEmber, flicker),
             9.0f * s, title);

    const float subY = titleY + titleDim.y + 6.0f * s;
    const char* subtitle = "ARENA I  \xC2\xB7  THE GREY THRESHOLD";
    const ImVec2 subDim = textSize(fonts().heading, 17.0f * s, subtitle);
    text(bg, fonts().heading, 17.0f * s, ImVec2{left + (titleDim.x - subDim.x) * 0.5f, subY}, col::kBoneDim, subtitle);
    ornamentRule(bg, ImVec2{left + titleDim.x * 0.5f, subY + subDim.y + 14.0f * s}, titleDim.x * 0.9f,
                 withAlpha(col::kBronze, 0.9f), s);

    const float menuW = 340.0f * s;
    beginOverlayWindow("##MainMenu", ImVec2{left - 22.0f * s, sc.min.y + sc.h() * 0.5f},
                       ImVec2{menuW, sc.h() * 0.4f});
    const float btn = 30.0f * s;
    if (menuButton("PLAY", btn, menuW, s)) {
        action = MainMenuAction::Play;
    }
    if (menuButton("SETTINGS", btn, menuW, s)) {
        action = MainMenuAction::Settings;
    }
    if (menuButton("QUIT", btn, menuW, s)) {
        action = MainMenuAction::Quit;
    }
    ImGui::End();

    // Dev entry, kept out of the main column.
    const float footH = 40.0f * s;
    beginOverlayWindow("##MainMenuFooter", ImVec2{sc.min.x + 14.0f * s, sc.max.y - footH - 14.0f * s},
                       ImVec2{260.0f * s, footH});
    if (menuButton("MAP EDITOR", 14.0f * s, 240.0f * s, s)) {
        action = MainMenuAction::MapEditor;
    }
    ImGui::End();

    // Build version, bottom right, so every playtest note can name its build.
    char version[32];
    std::snprintf(version, sizeof(version), "v%d.%d.%d", NU_VERSION_MAJOR, NU_VERSION_MINOR, NU_VERSION_PATCH);
    const float versionPx = 13.0f * s;
    const ImVec2 versionDim = textSize(fonts().semibold, versionPx, version);
    text(bg, fonts().semibold, versionPx,
         ImVec2{sc.max.x - versionDim.x - 18.0f * s, sc.max.y - versionDim.y - 16.0f * s}, col::kAsh, version);
    return action;
}

PauseAction drawPauseMenu(float s) {
    PauseAction action = PauseAction::None;
    const Screen sc = screen();
    dimBackdrop(ImGui::GetBackgroundDrawList(), sc, 0.55f);

    const ImVec2 size{380.0f * s, 330.0f * s};
    const ImVec2 min{sc.min.x + (sc.w() - size.x) * 0.5f, sc.min.y + (sc.h() - size.y) * 0.5f};
    beginOverlayWindow("##PauseMenu", min, size);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    framedPanel(dl, min, ImVec2{min.x + size.x, min.y + size.y}, s);
    const float cx = min.x + size.x * 0.5f;
    textCentered(dl, fonts().heading, 32.0f * s, cx, min.y + 30.0f * s, col::kBone, "PAUSED", 1.5f);
    ornamentRule(dl, ImVec2{cx, min.y + 84.0f * s}, size.x * 0.6f, col::kBronze, s);

    ImGui::SetCursorScreenPos(ImVec2{min.x + 20.0f * s, min.y + 108.0f * s});
    const float w = size.x - 40.0f * s;
    if (menuButton("RESUME", 24.0f * s, w, s, false)) {
        action = PauseAction::Resume;
    }
    ImGui::SetCursorScreenPos(ImVec2{min.x + 20.0f * s, ImGui::GetCursorScreenPos().y});
    if (menuButton("SETTINGS", 24.0f * s, w, s, false)) {
        action = PauseAction::Settings;
    }
    ImGui::SetCursorScreenPos(ImVec2{min.x + 20.0f * s, ImGui::GetCursorScreenPos().y});
    if (menuButton("MAIN MENU", 24.0f * s, w, s, false)) {
        action = PauseAction::MainMenu;
    }
    ImGui::End();
    return action;
}

DeathAction drawDeathMenu(float s, float elapsed, float time, const char* place) {
    DeathAction action = DeathAction::None;
    const Screen sc = screen();
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    const auto ramp = [elapsed](float from, float to) {
        const float t = std::clamp((elapsed - from) / (to - from), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };

    // The dark closes in from the edges as he goes down. The middle stays open: he lies there.
    const float dark = 0.45f * ramp(0.1f, 1.6f) + 0.55f * ramp(2.2f, 3.6f);
    const float midY = sc.min.y + sc.h() * 0.5f;
    const ImU32 above = withAlpha(IM_COL32(5, 3, 4, 255), 0.88f * dark);
    const ImU32 below = withAlpha(IM_COL32(26, 4, 4, 255), 0.90f * dark);
    bg->AddRectFilledMultiColor(sc.min, ImVec2{sc.max.x, midY}, above, above, withAlpha(above, 0.0f), withAlpha(above, 0.0f));
    bg->AddRectFilledMultiColor(ImVec2{sc.min.x, midY}, sc.max, withAlpha(below, 0.0f), withAlpha(below, 0.0f), below, below);
    vignette(bg, sc.min, sc.max, IM_COL32(0, 0, 0, 255), 0.55f * dark, 0.35f);

    const float cx = sc.min.x + sc.w() * 0.5f;
    const float titleA = ramp(kDeathTitleAt, kDeathTitleAt + 1.1f);
    if (titleA > 0.0f) {
        const float size = 76.0f * s;
        const char* title = "YOU FELL";
        const ImVec2 dim = textSize(fonts().title, size, title);
        const float y = sc.min.y + sc.h() * 0.13f + 10.0f * s * (1.0f - titleA);
        const float flicker = 0.88f + 0.12f * std::sin(time * 2.1f) * std::sin(time * 3.3f + 1.0f);
        glowText(bg, fonts().title, size, ImVec2{cx - dim.x * 0.5f, y}, withAlpha(col::kBloodBright, titleA),
                 withAlpha(col::kBloodBright, titleA * flicker), 11.0f * s, title);
        // The rule is drawn outward from the middle, and the place comes after it.
        const float ruleA = ramp(kDeathTitleAt + 0.35f, kDeathTitleAt + 1.3f);
        const float ruleY = y + dim.y + 18.0f * s;
        const float ruleHalf = dim.x * 0.6f * ruleA;
        bg->PushClipRect(ImVec2{cx - ruleHalf, ruleY - 20.0f * s}, ImVec2{cx + ruleHalf, ruleY + 20.0f * s}, true);
        ornamentRule(bg, ImVec2{cx, ruleY}, dim.x, withAlpha(col::kBronze, 0.85f * ruleA), s);
        bg->PopClipRect();
        if (place && place[0] != '\0') {
            textCentered(bg, fonts().heading, 19.0f * s, cx, ruleY + 16.0f * s,
                         withAlpha(col::kBone, 0.8f * ramp(kDeathTitleAt + 0.6f, kDeathTitleAt + 1.5f)), place, 1.5f);
        }
    }

    if (elapsed > kDeathMenuAt) {
        const ImVec2 size{360.0f * s, 96.0f * s};
        const ImVec2 min{cx - size.x * 0.5f, sc.max.y - sc.h() * 0.09f - size.y};
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.0f, 0.0f});
        beginOverlayWindow("##DeathMenu", min, size);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const int first = dl->VtxBuffer.Size;
        if (menuButton("RISE AGAIN", 28.0f * s, size.x, s, false)) {
            action = DeathAction::Retry;
        }
        if (menuButton("MAIN MENU", 20.0f * s, size.x, s, false)) {
            action = DeathAction::MainMenu;
        }
        fadeVertices(dl, first, ramp(kDeathMenuAt, kDeathMenuAt + 0.6f));
        ImGui::End();
        ImGui::PopStyleVar();
    }
    return action;
}

SettingsResult drawSettingsMenu(GameSettings& settings, SettingsTab& tab, float s, bool overScene,
                                const ControlsView& controls) {
    SettingsResult result;
    const Screen sc = screen();
    dimBackdrop(ImGui::GetBackgroundDrawList(), sc, overScene ? 0.6f : 0.45f);

    const ImVec2 size{580.0f * s, 470.0f * s};
    const ImVec2 min{sc.min.x + (sc.w() - size.x) * 0.5f, sc.min.y + (sc.h() - size.y) * 0.5f};
    const ImVec2 max{min.x + size.x, min.y + size.y};
    beginOverlayWindow("##Settings", min, size);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    framedPanel(dl, min, max, s);
    const float cx = min.x + size.x * 0.5f;
    textCentered(dl, fonts().heading, 30.0f * s, cx, min.y + 26.0f * s, col::kBone, "SETTINGS", 1.5f);
    ornamentRule(dl, ImVec2{cx, min.y + 76.0f * s}, size.x * 0.55f, col::kBronze, s);

    // Tabs as heading-font text buttons.
    struct TabDef {
        const char* label;
        SettingsTab value;
    };
    const TabDef tabs[] = {{"GENERAL", SettingsTab::General},
                           {"AUDIO", SettingsTab::Audio},
                           {"CONTROLS", SettingsTab::Controls},
                           {"CREDITS", SettingsTab::Credits}};
    constexpr int kTabCount = static_cast<int>(std::size(tabs));
    const float tabW = 128.0f * s;
    const float tabsX = cx - tabW * static_cast<float>(kTabCount) * 0.5f;
    for (int i = 0; i < kTabCount; ++i) {
        ImGui::SetCursorScreenPos(ImVec2{tabsX + static_cast<float>(i) * tabW, min.y + 92.0f * s});
        const bool selected = tab == tabs[i].value;
        if (selected) {
            const float y = min.y + 92.0f * s + 30.0f * s;
            dl->AddRectFilled(ImVec2{tabsX + static_cast<float>(i) * tabW + 24.0f * s, y},
                              ImVec2{tabsX + static_cast<float>(i + 1) * tabW - 24.0f * s, y + 2.0f * s}, col::kEmber);
        }
        if (menuButton(tabs[i].label, 17.0f * s, tabW, s, false)) {
            tab = tabs[i].value;
        }
    }

    const float contentX = min.x + 44.0f * s;
    const float contentW = size.x - 88.0f * s;
    const float labelW = contentW * 0.42f;
    ImGui::SetCursorScreenPos(ImVec2{contentX, min.y + 150.0f * s});
    ImGui::BeginGroup();
    const auto row = [&](const char* label) {
        ImGui::SetCursorScreenPos(ImVec2{contentX, ImGui::GetCursorScreenPos().y});
        ImGui::AlignTextToFramePadding();
        ImGui::PushFont(fonts().heading, 0.0f);
        ImGui::TextUnformatted(label);
        ImGui::PopFont();
        ImGui::SameLine(labelW);
        ImGui::SetNextItemWidth(contentW - labelW);
    };
    switch (tab) {
    case SettingsTab::General:
        row("Fullscreen  (F11)");
        result.fullscreenChanged = ImGui::Checkbox("##fullscreen", &settings.fullscreen);
        row("Mouse sensitivity");
        result.sensitivityChanged = ImGui::SliderFloat("##sens", &settings.mouseSensitivity, 0.2f, 2.5f, "%.2f");
        row("Interface scale");
        // Apply on release so the panel does not resize under the cursor mid-drag.
        ImGui::SliderFloat("##scale", &settings.guiScale, 0.75f, 2.5f, "%.2f");
        result.scaleChanged = ImGui::IsItemDeactivatedAfterEdit();
        row("Damage numbers");
        ImGui::Checkbox("##dmg", &settings.showDamageNumbers);
        break;
    case SettingsTab::Audio:
        row("Master volume");
        result.volumeChanged = ImGui::SliderFloat("##vol", &settings.masterVolume, 0.0f, 1.0f, "%.2f");
        row("Effects");
        result.volumeChanged |= ImGui::SliderFloat("##sfx", &settings.sfxVolume, 0.0f, 1.0f, "%.2f");
        row("Ambience");
        result.volumeChanged |= ImGui::SliderFloat("##amb", &settings.ambienceVolume, 0.0f, 1.0f, "%.2f");
        row("Music");
        result.volumeChanged |= ImGui::SliderFloat("##mus", &settings.musicVolume, 0.0f, 1.0f, "%.2f");
        break;
    case SettingsTab::Controls: {
        // Scrolls like Credits; stops above the BACK button.
        const float listH = std::max(40.0f * s, max.y - 84.0f * s - ImGui::GetCursorScreenPos().y);
        ImGui::SetCursorScreenPos(ImVec2{contentX, ImGui::GetCursorScreenPos().y});
        ImGui::BeginChild("##controls", ImVec2{contentW, listH}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
        const float buttonW = contentW - labelW - ImGui::GetStyle().ScrollbarSize - 8.0f * s;
        ImGui::PushFont(fonts().serif, 0.0f);
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col::kBoneDim),
                           "Click a binding, then press a key or mouse button. Esc cancels.");
        ImGui::PopFont();
        ImGui::Spacing();
        // Compact rows so most of the list shows without scrolling.
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2{ImGui::GetStyle().FramePadding.x, 2.0f * s});
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{ImGui::GetStyle().ItemSpacing.x, 4.0f * s});
        for (size_t i = 0; i < kActionCount; ++i) {
            const auto action = static_cast<Action>(i);
            const nu::InputBinding binding = settings.controls[action];
            const std::vector<Action> clash = conflictsWith(settings.controls, action);
            const bool capturing = controls.capturing == static_cast<int>(i);

            ImGui::PushID(static_cast<int>(i));
            ImGui::AlignTextToFramePadding();
            ImGui::PushFont(fonts().heading, 0.0f);
            ImGui::TextUnformatted(actionName(action));
            ImGui::PopFont();
            ImGui::SameLine(labelW);

            char label[96];
            if (capturing) {
                std::snprintf(label, sizeof(label), "Press a key...");
            } else if (!clash.empty()) {
                std::snprintf(label, sizeof(label), "%s   (also %s)", nu::inputBindingName(binding),
                              actionName(clash.front()));
            } else {
                std::snprintf(label, sizeof(label), "%s", nu::inputBindingName(binding));
            }
            const bool tinted = capturing || !clash.empty();
            if (tinted) {
                ImGui::PushStyleColor(ImGuiCol_Text, capturing ? col::kEmber : col::kBloodBright);
            }
            ImGui::PushFont(fonts().serif, ImGui::GetStyle().FontSizeBase * 1.12f);
            if (ImGui::Button(label, ImVec2{buttonW, 0.0f})) {
                result.bindAction = static_cast<int>(i);
            }
            ImGui::PopFont();
            if (tinted) {
                ImGui::PopStyleColor();
            }
            ImGui::PopID();
        }
        ImGui::PopStyleVar(2);
        ImGui::Spacing();
        if (controls.notice != nullptr && controls.notice[0] != '\0') {
            ImGui::PushFont(fonts().serif, 0.0f);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col::kEmber), "%s", controls.notice);
            ImGui::PopFont();
        }
        if (menuButton("RESET TO DEFAULTS", 15.0f * s, buttonW + labelW, s, false)) {
            result.resetControls = true;
        }
        ImGui::EndChild();
        break;
    }
    case SettingsTab::Credits: {
        // Scrolls if the list outgrows the panel (it stops above the BACK button).
        const float creditsH = std::max(40.0f * s, max.y - 84.0f * s - ImGui::GetCursorScreenPos().y);
        ImGui::SetCursorScreenPos(ImVec2{contentX, ImGui::GetCursorScreenPos().y});
        ImGui::BeginChild("##credits", ImVec2{contentW, creditsH}, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
        const auto heading = [&](const char* h) {
            ImGui::SetCursorScreenPos(ImVec2{contentX, ImGui::GetCursorScreenPos().y + 4.0f * s});
            ImGui::PushFont(fonts().heading, 0.0f);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(col::kBronze), "%s", h);
            ImGui::PopFont();
        };
        const auto line = [&](const char* l) {
            ImGui::SetCursorScreenPos(ImVec2{contentX, ImGui::GetCursorScreenPos().y});
            // Wrap position is window-local, not screen space (screen x wrapped past the panel);
            // keep clear of the scrollbar.
            ImGui::PushTextWrapPos(contentX + contentW - ImGui::GetStyle().ScrollbarSize - 10.0f * s -
                                   ImGui::GetWindowPos().x);
            ImGui::PushFont(fonts().serif, ImGui::GetStyle().FontSizeBase * 1.12f);
            ImGui::TextUnformatted(l);
            ImGui::PopFont();
            ImGui::PopTextWrapPos();
        };
        heading("AUDIO");
        line("Sound effects courtesy of Zapsplat (www.zapsplat.com).");
        line("Footsteps, menu and impact sounds built from Kenney packs (kenney.nl) - CC0.");
        line("Additional sound effects generated with ElevenLabs.");
        heading("MODELS");
        line("Scoriath, Imp, Hellhound and Brute sculpts generated with TRELLIS.2, with Pixal3D for all but the Imp.");
        line("Image processing with Meta DINOv3 and BiRefNet.");
        heading("FONTS");
        line("Cinzel & Cinzel Decorative by Natanael Gama - SIL Open Font License 1.1");
        line("Inter by Rasmus Andersson - SIL Open Font License 1.1");
        line("EB Garamond by Georg Duffner & Octavio Pardo - SIL Open Font License 1.1");
        ImGui::EndChild();
        break;
    }
    }
    ImGui::EndGroup();

    ImGui::SetCursorScreenPos(ImVec2{cx - 110.0f * s, max.y - 72.0f * s});
    if (menuButton("BACK", 22.0f * s, 220.0f * s, s, false)) {
        result.back = true;
    }
    ImGui::End();
    return result;
}

void drawScreenFade(float alpha) {
    if (alpha <= 0.001f) {
        return;
    }
    const Screen sc = screen();
    ImGui::GetForegroundDrawList()->AddRectFilled(sc.min, sc.max, withAlpha(IM_COL32(0, 0, 0, 255), alpha));
}

} // namespace nine::ui
