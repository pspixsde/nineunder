#pragma once

// Ink as a liquid (presentation only): what a shot throws up where it lands in a pool, Inkin or the fall, and what
// the ink does to whoever wades in it. A splash is thin and quick: a film that tears, a slim spout, spray, ripples.
// Only where it has hold of somebody does it hang on, in cords. Drawn as kMapSludge meshes, in the same ink as the
// still surface (inkSurface in mesh.slang), which drawMapObjects and arena_greybox.cpp draw.

#include "arena_fx.hpp"

#include "nu/render/mesh.hpp"

#include <array>
#include <random>
#include <span>
#include <vector>

namespace nine {

/// How high the ink stands over the ground an ink pool is placed on.
inline constexpr float kInkPoolDepth = 0.15f;

/// A level stretch of ink: a pool, or Inkin itself.
struct InkSheet {
    nu::Vec3 centre{0.0f}; ///< On the surface.
    float radius = 1.0e6f;
};

/// One leg of somebody in the ink.
struct InkLeg {
    nu::Vec3 knee{0.0f};
    nu::Vec3 foot{0.0f};
};

class InkFx {
public:
    void create(nu::MeshFactory& factory);
    void destroy(nu::MeshFactory& factory);
    void reset();
    void update(float dt);

    /// Something heavy lands in level ink. `power` 1 = a fireball. `hot`: molten rock, which the ink puts out.
    void plunge(const nu::Vec3& at, float power, bool hot, const InkSheet& sheet);
    /// It goes into the ink fall instead, whose face looks along `normal`; the fall takes it down with it.
    void intoFall(const nu::Vec3& at, const nu::Vec3& normal, float power, bool hot);

    /// Molten rock bursts on ground that stands under a finger of water: what that adds to the burst.
    void puddle(const nu::Vec3& at, float power);

    /// Once a tick while he stands in it. `depth` 0..1: how far it has him.
    void wade(const std::array<InkLeg, 2>& legs, const nu::Vec3& velocity, float depth, const InkSheet& sheet, float dt);
    /// Once a tick on dry ground: what still hangs on his legs lets go. `wet` 1..0.
    void dripOff(const std::array<InkLeg, 2>& legs, float wet, float dt);
    /// A foot goes down in it.
    void step(const nu::Vec3& at, float strength, const InkSheet& sheet);
    /// The print a wet foot leaves on the ground.
    void print(const nu::Vec3& at, float wet);

    /// `back`: seconds from the last tick back to the moment drawn.
    void appendDraws(const SpriteView& view, float back, std::vector<nu::DrawItem>& out) const;
    void appendLights(std::vector<nu::PointLight>& out) const;

private:
    /// Ink in the air.
    struct Drop {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        float age = 0.0f;
        float lifetime = 1.6f;
        float size = 0.05f;
        float floor = -1.0e6f;
        bool rings = false; ///< It falls back into ink, not onto stone.
        int shape = 0;
    };
    /// The ink that stands up round a foot going down in it.
    struct Crown {
        nu::Vec3 position{0.0f};
        nu::Vec3 axis{0.0f, 1.0f, 0.0f};
        float turn = 0.0f;
        float age = 0.0f;
        float lifetime = 0.6f;
        float radius = 0.4f;
        float height = 0.5f;
        int shape = 0;
    };
    /// The film of ink a splash throws up: it breaks into threads and is gone (inkFilmBody in mesh.slang).
    struct Film {
        nu::Vec3 position{0.0f};
        nu::Vec3 axis{0.0f, 1.0f, 0.0f};
        float turn = 0.0f;
        float age = 0.0f;
        float lifetime = 0.4f;
        float radius = 0.35f;
        float height = 0.45f;
        float sag = 0.0f; ///< m/s: the fall drags it down.
        float seed = 0.0f;
    };
    /// The hollow closes and spits a slim spout back up.
    struct Jet {
        nu::Vec3 position{0.0f};
        float age = 0.0f; ///< < 0: not yet.
        float lifetime = 0.45f;
        float height = 0.6f;
        float width = 0.05f;
        bool pinched = false;
    };
    /// A slow swell running outward.
    struct Ring {
        nu::Vec3 position{0.0f};
        float age = 0.0f; ///< < 0: not yet.
        float lifetime = 1.4f;
        float from = 0.2f;
        float to = 1.0f;
        float height = 0.04f;
    };
    /// A blister of gas over the drowned rock. It swells and bursts.
    struct Blister {
        nu::Vec3 position{0.0f};
        float age = 0.0f; ///< < 0: not yet.
        float lifetime = 0.5f;
        float size = 0.08f;
    };
    /// Molten rock going out in the ink.
    struct Clot {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        nu::Vec3 axis{0.0f, 1.0f, 0.0f};
        float turn = 0.0f;
        float spin = 0.0f;
        float age = 0.0f;
        float lifetime = 1.0f;
        float size = 0.1f;
        float surface = -1.0e6f;
        bool under = false;
        int shape = 0;
    };
    /// Its glow coming up through the ink.
    struct Glow {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        nu::Vec3 normal{0.0f, 1.0f, 0.0f};
        float age = 0.0f;
        float lifetime = 1.2f;
        float size = 1.2f;
        float power = 1.0f;
    };
    struct Steam {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        float age = 0.0f; ///< < 0: not yet.
        float lifetime = 1.2f;
        float size = 0.6f;
        float density = 0.5f;
        float seed = 0.0f;
    };
    /// The last of its fire, snuffed out.
    struct Flame {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        float age = 0.0f;
        float lifetime = 0.16f;
        float size = 0.25f;
        float seed = 0.0f;
    };
    /// A wet print.
    struct Print {
        nu::Vec3 position{0.0f};
        float turn = 0.0f;
        float seed = 0.0f;
        float radius = 0.2f;
        float age = 0.0f;
    };
    /// A cord of ink that has hold of a leg: from where it stands in the pool to where it holds on.
    struct Cord {
        nu::Vec3 root{0.0f};
        nu::Vec3 tip{0.0f};
        nu::Vec3 heldTip{0.0f}; ///< Last tick's.
        float hold = 0.5f;      ///< Where on the leg, 0 foot .. 1 knee.
        float side = 0.0f;      ///< Radians round the leg.
        float grown = 0.0f;     ///< 0..1
        float rest = 0.0f;      ///< Seconds until it reaches out again.
        float width = 0.03f;
    };

    void add(const Drop& drop);
    void add(const Ring& ring);
    void add(const Steam& steam);
    void add(const Clot& clot);
    /// A Film along `axis`.
    void sheet(const nu::Vec3& at, const nu::Vec3& axis, float radius, float height, float seconds, float sag);
    /// A ring that ends at the pool's edge.
    void swell(const nu::Vec3& at, float reach, float height, float seconds, float delay, const InkSheet& sheet);
    [[nodiscard]] float unit() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_); }
    [[nodiscard]] float spread() { return 2.0f * unit() - 1.0f; }
    [[nodiscard]] nu::Vec3 anywhere();
    void letGo(Cord& cord);

    std::array<nu::GpuMesh, 3> gobbets_{};
    std::array<nu::GpuMesh, 3> crowns_{};
    nu::GpuMesh film_{};
    nu::GpuMesh jet_{};
    nu::GpuMesh ring_{};
    nu::GpuMesh dome_{};
    nu::GpuMesh cord_{};
    nu::GpuMesh collar_{};
    nu::GpuMesh plane_{};
    std::vector<Drop> drops_;
    std::vector<Crown> crownsUp_;
    std::vector<Film> films_;
    std::vector<Jet> jets_;
    std::vector<Ring> rings_;
    std::vector<Blister> blisters_;
    std::vector<Clot> clots_;
    std::vector<Glow> glows_;
    std::vector<Steam> steam_;
    std::vector<Flame> flames_;
    std::vector<Print> prints_;
    std::array<std::array<Cord, 5>, 2> cords_{};
    std::array<nu::Vec4, 2> collars_{};     ///< Where each leg goes in, and how thick the ink stands round it (0: it does not).
    std::array<nu::Vec4, 2> heldCollars_{};
    float bowDue_ = 0.0f; ///< Metres until the next swell in front of him.
    float dripDue_ = 0.0f;
    std::mt19937 rng_{23u};
};

} // namespace nine
