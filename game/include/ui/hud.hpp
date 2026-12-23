#pragma once

#include <imgui.h>

#include <array>
#include <vector>

namespace nine::ui {

/// One ability slot as the HUD needs it (all times in seconds).
struct AbilitySlot {
    const char* key = "";
    ImTextureRef icon{};
    bool hasIcon = false;
    float cooldown = 0.0f;    // remaining
    float cooldownMax = 0.0f; // full duration
    float active = 0.0f;      // remaining active time (barrier / ult), 0 when inactive
    float activeMax = 0.0f;
    int charges = 0;          // ready charges, when chargesMax > 1 (Twin Flow)
    int chargesMax = 0;
};

struct EnemyMarker {
    ImVec2 screen{};
    float hpPct = 1.0f;
    bool aggroed = false;
    bool windingUp = false;
    bool finishable = false; // hurt enough for the finisher
    bool prompted = false;   // the finisher's button stands over its bar
};

/// The button to press, on the enemy the finisher would take now.
struct FinisherPrompt {
    int target = -1; // which enemy (-1: none); a new one pops in
    ImVec2 screen{}; // the enemy's HP bar; the button stands over it, clear of Scoriath's back
    const char* key = "";
    bool rightMouse = false; // drawn as a mouse with that button lit
};

struct DamagePopup {
    ImVec2 screen{};
    float amount = 0.0f;
    float age = 0.0f;      // seconds since spawn
    float lifetime = 1.0f;
    bool heal = false;     // HP gained, not damage
};

/// Read-only snapshot of game state, rebuilt by GameApp every frame.
struct HudModel {
    float hp = 0.0f;
    float maxHp = 1.0f;
    float barrierPct = 0.0f; // remaining barrier absorb, 0..1 of max HP
    int clipSize = 6;
    int shotsLeft = 6;
    bool reloading = false;
    float reloadProgress = 0.0f; // 0..1
    std::array<AbilitySlot, 4> abilities{}; // Q, SHIFT, E, SPACE (ult)
    int nox = 0;
    int pureNox = 0;
    int level = 1;
    int xp = 0;     // into the current level
    int xpNext = 1; // to the next level
    int levelToast = 0;              // level just reached (0 = no toast)
    const char* levelToastSub = nullptr;
    float levelToastAlpha = 0.0f;
    float levelToastAge = 0.0f;      // seconds since it appeared
    bool skillTreeOpen = false;
    const char* skillTreeKey = "TAB";
    int skillsAffordable = 0; // nodes you can buy now (PLAYTEST #19: the SKILLS hint glows)
    int majorsAffordable = 0; // of those, majors (a stronger, gold glow)
    int enemiesAlive = 0;
    int wave = 1;      // 1-based encounter wave
    int waveCount = 1;
    bool inkStirring = false;  // between waves, next one telegraphed
    bool arenaCleared = false; // all waves dead, gate open
    const char* banner = nullptr; // big centre title (nullptr = none)
    const char* bannerSub = nullptr;
    float bannerAlpha = 0.0f;
    float bannerY = 0.28f; ///< Of the screen's height.
    bool bannerScene = false; ///< In a cutscene: larger and clearer.
    float bannerShade = 0.42f; ///< The dark behind it. 0: against the open sky, where only the letters are outlined.
    float fireSpread = 0.0f; // 0..1, recent-shot crosshair bloom
    float hitMarker = 0.0f;  // 0..1, recent confirmed hit
    float damageFlash = 0.0f; // 0..1
    bool slowed = false;
    float fps = 0.0f;
    std::vector<EnemyMarker> enemies;
    std::vector<DamagePopup> popups;
    FinisherPrompt finisher;
};

class Hud {
public:
    void draw(const HudModel& model, float scale);
    /// Snap animated values (e.g. the HP damage chip) to the model, e.g. on retry.
    void reset() { initialized_ = false; }
    /// The banner alone (cutscenes).
    void drawBanner(ImDrawList* dl, const HudModel& m, float s);

private:
    void drawVitals(ImDrawList* dl, const HudModel& m, float s);
    void drawAbilities(ImDrawList* dl, const HudModel& m, float s);
    void drawCurrencies(ImDrawList* dl, const HudModel& m, float s);
    void drawObjective(ImDrawList* dl, const HudModel& m, float s);
    void drawLevelToast(ImDrawList* dl, const HudModel& m, float s);
    void drawCrosshair(ImDrawList* dl, const HudModel& m, float s);
    void drawEnemies(ImDrawList* dl, const HudModel& m, float s);
    void drawFinisherPrompt(ImDrawList* dl, const HudModel& m, float s);
    void drawPopups(ImDrawList* dl, const HudModel& m, float s);
    void drawScreenEffects(ImDrawList* dl, const HudModel& m, float s);

    bool initialized_ = false;
    float chipHp_ = 0.0f;
    float chipDelay_ = 0.0f;
    float lastHp_ = 0.0f;
    float dripAge_ = 1.0f; // 0..1 since the last HP loss; 1 = no blood running
    std::array<float, 4> readyFlash_{};
    std::array<bool, 4> wasCooling_{};
    float time_ = 0.0f;
    FinisherPrompt prompt_{};  // the last one shown
    float promptShown_ = 0.0f; // 0..1, pops in and fades out
    float healGlow_ = 0.0f;    // 1 while the HP bar grows, then fading
};

} // namespace nine::ui
