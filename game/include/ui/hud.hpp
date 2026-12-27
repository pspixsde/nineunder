#pragma once

// The gameplay HUD. Where things are: level, XP, Nox and the call to spend it upper left; health,
// barrier and ammo lower left; abilities lower right; wave and titles top centre.
// Its art (basalt frames over a molten seam, icons, fire, smoke) is made by assets/source/ui.

#include <imgui.h>

#include <array>
#include <vector>

namespace nine::ui {

/// Images the HUD draws with. `*Heat` lies over its frame and shows how hot it is.
enum class Art : int {
    IconWave, ///< The icons stand in slot order.
    IconDash,
    IconBarrier,
    IconUlt,
    Ring,
    RingHeat,
    RingLevel,
    RingLevelHeat,
    RingUlt,
    RingUltHeat,
    Bar,
    BarHeat,
    Slag,
    SlagHeat,
    Lava,      ///< Tiles left to right.
    FlameBody, ///< 4 x 4 frames of fire standing on a ring.
    FlameCore,
    Nox,
    PureNox,
    Glow,
    Rays,
    Smoke,
    Rule,
    CurseStones, ///< 4 x 4: a stone for each `Curse`, then an empty place.
    CurseSigns,  ///< The light in them, white: tinted by rank.
    SkillEmblems, ///< 4 x 4, in the order of kSkillEmblems: molten.
    SkillEmblemsCold,
    SkillSigns, ///< 4 x 4, in the order of kSkillSigns: white.
    Count
};
inline constexpr size_t kArtCount = static_cast<size_t>(Art::Count);
/// Data path of an image ("ui/hud/ring.png").
[[nodiscard]] const char* artFile(Art art);
/// Textures by `Art`; one without a texture is not drawn.
using HudArt = std::array<ImTextureRef, kArtCount>;

/// One ability slot as the HUD needs it (all times in seconds).
struct AbilitySlot {
    const char* key = "";
    float cooldown = 0.0f;    // remaining
    float cooldownMax = 0.0f; // full duration
    float active = 0.0f;      // remaining active time (barrier / ult), 0 when inactive
    float activeMax = 0.0f;
    int charges = 0;          // ready charges, when chargesMax > 1 (Twin Flow)
    int chargesMax = 0;
};

/// The call to spend Nox (skill_tree.hpp `SkillCall`).
enum class PowerCall {
    None,
    Nox,
    PurePath, ///< Pure Nox held, no major linked yet.
    PureReady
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
    int nextPureLevel = 0;           // the level that pays the next Pure Nox (0 = none)
    int levelToast = 0;              // level just reached (0 = no toast)
    const char* levelToastSub = nullptr;
    float levelToastAlpha = 0.0f;
    float levelToastAge = 0.0f;      // seconds since it appeared
    bool skillTreeOpen = false;
    const char* skillTreeKey = "TAB";
    PowerCall powerCall = PowerCall::None;
    int skillsInReach = 0;  // nodes you can buy now
    bool lull = false;      // nobody is after him: a good moment to spend
    int enemiesAlive = 0;
    int wave = 1;      // 1-based encounter wave
    int waveCount = 1;
    const char* place = nullptr; ///< Where he is, in a level of places ("" between them); then `goal` says what to do.
    const char* goal = nullptr;
    const char* testEnemy = nullptr;
    bool stirring = false;     // between waves, next one telegraphed
    bool wardens = false;
    bool enraged = false;
    float wardenHp[2]{};
    const char* boss = nullptr; ///< One that has the top of the screen to itself, awake.
    float bossHp = 1.0f;
    int bossEyes = 0; ///< Those she still sees with.
    bool arenaCleared = false; // all waves dead, gate open
    const char* banner = nullptr; // title, top centre (nullptr = none)
    const char* bannerSub = nullptr;
    float bannerAlpha = 0.0f;
    float bannerY = 0.0f; ///< Of the screen's height; cutscenes only. In play it takes the wave line's place.
    bool bannerScene = false; ///< In a cutscene: larger and clearer.
    float bannerShade = 0.5f; ///< The smoke behind it. 0: against the open sky, where only the letters are outlined.
    float fireSpread = 0.0f; // 0..1, recent-shot crosshair bloom
    float hitMarker = 0.0f;  // 0..1, recent confirmed hit
    float damageFlash = 0.0f; // 0..1
    bool slowed = false;
    float swift = 0.0f; // 0..1, what is left of the dash's burst of speed
    float fps = 0.0f;
    std::vector<EnemyMarker> enemies;
    std::vector<DamagePopup> popups;
    FinisherPrompt finisher;
};

/// A key: a small iron plate with its corners cut. Centred on `center`.
void keyCap(ImDrawList* dl, ImVec2 center, const char* key, float size, float s, ImU32 border, ImU32 ink, float alpha = 1.0f);
[[nodiscard]] float keyCapWidth(const char* key, float size);

class Hud {
public:
    void setArt(const HudArt& art) { art_ = art; }
    void draw(const HudModel& model, float scale);
    /// Snap animated values (e.g. the HP damage chip) to the model, e.g. on retry.
    void reset() { initialized_ = false; }
    /// The banner alone (cutscenes).
    void drawBanner(ImDrawList* dl, const HudModel& m, float s);
    /// One image, for menus that show the same things (the skill tree's wallet).
    void image(ImDrawList* dl, Art art, ImVec2 center, ImVec2 half, ImU32 tint = IM_COL32_WHITE) const;
    /// One of the 4 x 4 pictures in `art`.
    void tile(ImDrawList* dl, Art art, int index, ImVec2 center, float half, ImU32 tint = IM_COL32_WHITE) const;
    /// The same, cut round.
    void tileDisc(ImDrawList* dl, Art art, int index, ImVec2 center, float radius, ImU32 tint = IM_COL32_WHITE) const;
    /// Fire standing on a circle of `radius`.
    void flameRing(ImDrawList* dl, ImVec2 center, float radius, ImU32 body, ImU32 core, float speed, float phase) const;

private:
    /// A bit of Nox on its way from him to the counter.
    struct Mote {
        ImVec2 from{};
        ImVec2 bend{};
        float age = 0.0f; // negative: waits
        float life = 1.0f;
        bool pure = false;
    };

    void animate(const HudModel& m, float dt, float s);
    void drawVitals(ImDrawList* dl, const HudModel& m, float s);
    void drawAmmo(ImDrawList* dl, const HudModel& m, ImVec2 at, float s);
    void drawAbilities(ImDrawList* dl, const HudModel& m, float s);
    void drawProgress(ImDrawList* dl, const HudModel& m, float s);
    void drawPowerCall(ImDrawList* dl, const HudModel& m, ImVec2 at, float s);
    void drawMotes(ImDrawList* dl, float s);
    void drawObjective(ImDrawList* dl, const HudModel& m, float s);
    void drawCrosshair(ImDrawList* dl, const HudModel& m, float s);
    void drawEnemies(ImDrawList* dl, const HudModel& m, float s);
    void drawFinisherPrompt(ImDrawList* dl, const HudModel& m, float s);
    void drawPopups(ImDrawList* dl, const HudModel& m, float s);
    void drawScreenEffects(ImDrawList* dl, const HudModel& m, float s);

    [[nodiscard]] bool has(Art art) const;
    void imageTurned(ImDrawList* dl, Art art, ImVec2 center, float half, float angle, ImU32 tint) const;
    /// Moving lava between two corners; its right end laps like a liquid.
    void lavaFill(ImDrawList* dl, ImVec2 min, ImVec2 max, float lap, ImU32 tint, int seed) const;

    HudArt art_{};
    bool initialized_ = false;
    float time_ = 0.0f;
    // Health
    float chipHp_ = 0.0f;
    float chipDelay_ = 0.0f;
    float lastHp_ = 0.0f;
    float hurt_ = 0.0f;     // 1 on a hit, then fading
    float healGlow_ = 0.0f; // 1 while the HP bar grows, then fading
    float barrierShown_ = 0.0f;
    std::vector<float> pipHeat_;
    // Abilities
    std::array<float, 4> readyFlash_{};
    std::array<float, 4> slotHeat_{};
    std::array<bool, 4> wasCooling_{};
    // Level, Nox and the call to spend it
    int lastNox_ = 0;
    int lastPure_ = 0;
    int noxShown_ = 0; // counts up when the motes arrive
    int pureShown_ = 0;
    float noxPulse_ = 0.0f;
    float purePulse_ = 0.0f;
    float xpShown_ = 0.0f; // level + fraction
    float xpGlow_ = 0.0f;
    std::vector<Mote> motes_;
    PowerCall call_ = PowerCall::None; // the one on screen (kept while it fades)
    float callShown_ = 0.0f;
    float callSwell_ = 0.0f; // 0 at rest .. 1 unfolded
    float swellTime_ = 0.0f; // seconds it stays unfolded
    float sinceSwell_ = 0.0f;
    bool wasLull_ = false;
    // The wave
    int waveSeen_ = 0;  // which wave waveTotal_ belongs to
    int waveTotal_ = 0; // most enemies alive at once in it
    // The finisher's button
    FinisherPrompt prompt_{};  // the last one shown
    float promptShown_ = 0.0f; // 0..1, pops in and fades out
};

} // namespace nine::ui
