#pragma once

// What vestiges are doing right now: stones on the ground, effects under way, the screen they are shown in.
// Never saved: what he carries is RunState::vestiges, the rules are in vestiges.hpp. Used by game_vestiges.cpp (what they
// do), game_vestige_fx.cpp (how it looks) and game_vestige_screen.cpp (HUD and screen).

#include "vestiges.hpp"

#include <optional>
#include <vector>

namespace nine {

/// A stone on the ground.
struct VestigeDrop {
    HeldVestige stone{};     ///< Empty: at its place in the level, but what it is comes out only as he gets near.
    nu::Vec3 ground{0.0f};   ///< Under it.
    nu::Vec3 from{0.0f};     ///< It falls from here.
    float age = 0.0f;
    float seed = 0.0f;
    int id = 0;              ///< Never used twice in a run.
    bool bowl = false;       ///< It lies in a bowl of stone, which stays when it is gone.
    bool taken = false;
    VestigeWant want = VestigeWant::Any;
};

/// The Undertow.
struct InkWhirl {
    nu::Vec3 at{0.0f}; ///< On the ground.
    float age = 0.0f;
    int rank = 1;
};

/// The Empty Husk, as spit meets it.
inline constexpr float kDecoyRadius = 0.55f;
inline constexpr float kDecoyHalfHeight = 0.7f;

/// The Empty Husk.
struct Decoy {
    nu::Vec3 feet{0.0f};
    float yaw = 0.0f;
    float left = 0.0f;
    float shaken = 0.0f; ///< 1 at a blow, then fading.
    int rank = 1;
};

/// Damage that comes a moment later, so that nothing kills in the middle of a kill.
struct VestigeStrike {
    nu::Vec3 at{0.0f};
    float delay = 0.0f;
    float damage = 0.0f;
    float radius = 0.0f; ///< 0: only `target`.
    int target = -1;     ///< enemies_ index. With a radius: whom it spares.
};

/// A ring that runs outward over the ground.
struct VestigeRing {
    nu::Vec3 at{0.0f};
    float radius = 1.0f;
    float age = 0.0f;
    float life = 0.5f;
    nu::Vec3 color{1.0f};
};

/// The Toll Link: a chain that shows for a moment.
struct VestigeLink {
    nu::Vec3 a{0.0f};
    nu::Vec3 b{0.0f};
    float age = 0.0f;
};

enum class VestigeScreen {
    Closed,
    Look,   ///< What he carries.
    Choose, ///< Something has to make room for the stone at his feet.
    Weigh   ///< At the great scales.
};

struct VestigePlay {
    std::vector<VestigeDrop> drops;
    int nextId = 1;
    int closest = -1;           ///< Id of the stone F would take, -1: none.
    bool atScales = false;
    float hold = -1.0f;      ///< Seconds F has been down on `closest`; < 0: it is not.

    float halt = 0.0f;       ///< The Stopped Count: seconds left,
    float haltTotal = 1.0f;  ///< of these.
    float haltInterest = 0.0f;
    std::optional<InkWhirl> whirl;
    std::optional<Decoy> decoy;
    struct Loss {
        float hp = 0.0f;
        float age = 0.0f;
    };
    std::vector<Loss> losses; ///< The Sunk Pan's.
    int hunt = 0;            ///< The Endless Hunt: kills that count,
    float huntLeft = 0.0f;   ///< and for how long yet.
    int strokes = 0;         ///< The Fifth Stroke: hits since the last.
    float unhurt = 0.0f;     ///< The River's Crust: seconds.
    bool crust = false;
    float thirst = 0.0f;     ///< The Sinner's Thirst: seconds left out of the ink.
    std::vector<VestigeStrike> strikes;
    std::vector<VestigeRing> rings;
    std::vector<VestigeLink> links;

    VestigeScreen screen = VestigeScreen::Closed;
    std::optional<VestigeSlot> picked; ///< On the screen.
    float screenAge = 0.0f;
    float weighedAge = 99.0f;          ///< Since the great scales last gave something back.
    std::string note;                  ///< A line under the HUD's slots: what just happened.
    float noteLeft = 0.0f;
    std::array<float, kActiveVestiges + kMaxPassiveVestiges> flash{}; ///< Per slot, active ones first: 1 as it works, fading.
};

} // namespace nine
