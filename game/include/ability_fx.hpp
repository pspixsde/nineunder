#pragma once

// What Scoriath's fire does outside his body (presentation only): his shots and the wake they drag, the
// burst where they land, the ground his slide tears open, and the eruption of the ultimate. And what a
// Warden's iron does, which is no fire at all: the air it cuts and the stone it breaks (steel_fx.cpp).
// Fire on his body: body_fire.hpp. What burns and hurts: ScorchZone and Projectile in game_app.hpp.

#include "arena_fx.hpp"

#include "nu/render/mesh.hpp"

#include <array>
#include <cstdint>
#include <random>
#include <span>
#include <vector>

namespace nine {

class AbilityFx {
public:
    void create(nu::MeshFactory& factory);
    void destroy(nu::MeshFactory& factory);
    /// Everything out and gone (a new run).
    void reset();
    void update(float dt);
    /// Its broken stones, for whatever else breaks the ground.
    [[nodiscard]] std::span<const nu::GpuMesh> rocks() const { return rocks_; }

    /// A new shot leaves a claw at `at`; returns the id its wake is extended with. `power` 1 = a fireball.
    int launch(const nu::Vec3& at, const nu::Vec3& direction, const nu::Vec3& carried, float power);
    /// The shot has come to `at`.
    void extendWake(int id, const nu::Vec3& at);
    /// A blade too fast to see: the air it cut hangs there for `seconds`, bright where its edge went. `heel` and `toe`:
    /// the ends of the edge. `age`: how long ago it was there. `floor`: the ground it drags dust off. (steel_fx.cpp)
    int beginSlash(const nu::Vec3& heel, const nu::Vec3& toe, float seconds, float strength = 1.0f);
    void extendSlash(int id, const nu::Vec3& heel, const nu::Vec3& toe, float age, float floor);
    /// Iron strikes stone at `at`: chips, dust rolling out and a few pale sparks along `out`; from `power` 1 up the
    /// paving breaks and its slabs stand up along `along`. (steel_fx.cpp)
    void smash(const nu::Vec3& at, const nu::Vec3& out, const nu::Vec3& along, float power, float floor);
    /// Iron gives way in mid-air at `at`: a spray of sparks along `out`, no dust. (steel_fx.cpp)
    void snap(const nu::Vec3& at, const nu::Vec3& out, float power, float floor);
    /// What a Warden's flame leaves behind over one tick: puffs, because the wake's straight stretches would gape in its bends.
    void shedFire(const nu::Vec3& at, const nu::Vec3& velocity, float dt);
    /// The shot itself: a tumbling clot of molten rock with fire torn back off it.
    void appendShot(const SpriteView& view, const nu::Vec3& at, const nu::Vec3& direction, float power, int id, float time,
                    std::vector<nu::DrawItem>& out) const;
    /// A shot lands on something facing `normal`. `body`: on a creature, so it stays small enough to see past.
    /// `floor`: height of the ground there.
    void burst(const nu::Vec3& at, const nu::Vec3& normal, float power, bool body, float floor);

    /// The slide: starts a track that burns for `seconds`, then lies there as char for a while.
    void beginTrack(float halfWidth, float seconds);
    /// He is at `feet` (on the ground), moving along `direction`.
    void extendTrack(const nu::Vec3& feet, const nu::Vec3& direction);
    void endTrack();

    /// A round scorch: it glows for `seconds`, then lies there as char and goes.
    void scorch(const nu::Vec3& at, float halfWidth, float seconds);

    /// The ultimate, before the eruption: everything loose is drawn into his `core`. `t` 0..1. Once a tick.
    void gather(const nu::Vec3& core, float t, float dt);
    /// He bursts: fire, sparks and stone out of `body` (points all over him) in every direction, the ground under
    /// him breaks up, and for most of a second jets of fire stand out of him (pour).
    void erupt(std::span<const nu::Vec3> body, const nu::Vec3& feet);
    /// Every tick after erupt(): keeps the jets burning while they last.
    void pour(std::span<const nu::Vec3> body, float dt);

    /// The barrier goes up; from then on tell updateBarrier() every tick where he is. (barrier_fx.cpp)
    void raiseBarrier(const nu::Vec3& centre, float floor);
    /// It takes a blow that comes from `from`.
    void strikeBarrier(const nu::Vec3& from);
    [[nodiscard]] bool insideBarrier(const nu::Vec3& p) const;
    /// It ends: `broken` it bursts, otherwise it burns away. `nova`: it goes off (Barrier Nova).
    void dropBarrier(bool broken, bool nova);
    /// `centre`: his capsule's. `health` 0..1, what it can still take. `fists`: both, for the clash that lights it.
    void updateBarrier(const nu::Vec3& centre, float floor, float health, std::span<const nu::Vec3> fists, float dt);
    /// `centre` as drawn this frame. Submit it with the other blended draws; it sorts itself round him.
    void appendBarrier(const SpriteView& view, const nu::Vec3& centre, float back, std::vector<nu::DrawItem>& out,
                       std::vector<nu::PointLight>& lights) const;

    /// `back`: seconds from the last tick back to the moment drawn.
    void appendDraws(const SpriteView& view, float back, std::vector<nu::DrawItem>& out) const;
    void appendBurns(std::vector<nu::BurnMark>& out) const;
    void appendLights(std::vector<nu::PointLight>& out) const;

private:
    struct Flame {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        nu::Vec3 axis{0.0f, 1.0f, 0.0f};
        float age = 0.0f;
        float lifetime = 0.3f;
        float size = 0.3f;
        float stretch = 1.4f;
        float drag = 4.0f; ///< 1/s
        float rise = 5.0f; ///< m/s^2
        float brightness = 1.0f;
        float seed = 0.0f;
        bool clearAim = true;
    };
    struct Spark {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        float age = 0.0f;
        float lifetime = 0.5f;
        float size = 0.008f;
        float floor = -1.0e6f;
        bool pale = false; ///< Struck off iron: white, and gone before it reddens.
    };
    /// A piece of rock, white-hot to black: thrown, or (`rooted`) a slab heaved up beside the slide's track.
    struct Chunk {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        nu::Vec3 axis{0.0f, 1.0f, 0.0f};
        nu::Vec3 shape{1.0f};
        float angle = 0.0f;
        float spin = 0.0f;
        float age = 0.0f;
        float lifetime = 1.0f;
        float size = 0.1f;
        float heat = 1.0f;
        float cooling = 1.0f; ///< Seconds until it is black.
        float floor = -1.0e6f;
        int mesh = 0;
        bool rooted = false;
        bool splinter = false; ///< A flat, sharp piece of the barrier instead of a stone.
        bool stone = false;    ///< Grey paving, never molten.
    };
    struct Smoke {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        float age = 0.0f;
        float lifetime = 1.0f;
        float size = 0.6f;
        float density = 0.5f;
        float seed = 0.0f;
        nu::Vec3 color{0.16f, 0.14f, 0.13f};
    };
    struct Wake {
        struct Point {
            nu::Vec3 position{0.0f};
            nu::Vec3 drift{0.0f};
            float age = 0.0f;
            float along = 0.0f;
        };
        int id = 0;
        float width = 0.3f;
        float lifetime = 0.4f;
        std::vector<Point> points; ///< Oldest first.
    };
    /// Where a blade went. Drawn as one ribbon whose rows are evenly spaced in time.
    struct Slash {
        struct Edge {
            nu::Vec3 heel{0.0f};
            nu::Vec3 toe{0.0f};
            float age = 0.0f;
        };
        int id = 0;
        float lifetime = 0.2f;
        float seed = 0.0f;
        float strength = 1.0f; ///< 0..1: how much of it is seen.
        std::vector<Edge> edges; ///< Oldest first.
    };
    struct Track {
        struct Point {
            nu::Vec3 position{0.0f};
            float age = 0.0f;
        };
        float halfWidth = 0.9f;
        float seconds = 3.0f;
        float seed = 0.0f;
        bool open = true;
        nu::Vec3 tip{0.0f}; ///< Where he is now, past the last point.
        std::vector<Point> points;
    };

    /// A round scorch.
    struct Pit {
        nu::Vec3 position{0.0f};
        float halfWidth = 1.0f;
        float seconds = 3.0f;
        float seed = 0.0f;
        float age = 0.0f;
    };
    /// One of the jets of fire standing out of him: from one point of his body, one way.
    struct Jet {
        size_t point = 0;
        nu::Vec3 direction{0.0f, 1.0f, 0.0f};
        float force = 1.0f;
    };

    struct Barrier {
        enum class State : std::uint8_t { None, Up, Dissolving, Bursting };
        struct Hit {
            nu::Vec3 direction{0.0f, 1.0f, 0.0f};
            float age = 1.0e3f;
        };
        State state = State::None;
        nu::Vec3 centre{0.0f};
        float floor = 0.0f;
        float health = 1.0f;
        float age = 0.0f;
        float ending = 0.0f; ///< Seconds since it began to go.
        float seed = 0.0f;
        std::array<Hit, 2> hits{};
    };

    void createShell(nu::MeshFactory& factory);
    void createRibbon(nu::MeshFactory& factory);
    void appendSlashes(const SpriteView& view, float back, std::vector<nu::DrawItem>& out) const;
    /// The point of the barrier in that direction from its middle.
    [[nodiscard]] nu::Vec3 onBarrier(const nu::Vec3& direction) const;
    void addFlame(const Flame& flame);
    void addSpark(const Spark& spark);
    void addChunk(const Chunk& chunk);
    void addSmoke(const Smoke& smoke);
    [[nodiscard]] float unit() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_); }
    [[nodiscard]] float spread() { return 2.0f * unit() - 1.0f; }
    /// A random direction, evenly over the sphere.
    [[nodiscard]] nu::Vec3 anywhere();
    void heave(const nu::Vec3& at, const nu::Vec3& direction, float halfWidth, float seconds);
    void burnTrack(float dt);
    /// Heat and char of ground that burns for `seconds`, `age` seconds after it was lit.
    [[nodiscard]] static float heatAt(float seconds, float age);
    [[nodiscard]] static float charAt(float seconds, float age);

    std::array<nu::GpuMesh, 4> rocks_{};
    std::array<nu::GpuMesh, 4> splinters_{};
    nu::GpuMesh sheath_{};
    std::array<nu::GpuMesh, 2> shells_{}; ///< The barrier's far side, seen from inside, and its near side.
    static constexpr int kRibbonRows = 64;
    static constexpr size_t kMaxSlashes = 6;
    nu::GpuMesh ribbon_{};
    mutable std::array<std::array<nu::Mat4, kRibbonRows>, kMaxSlashes> ribbonRows_{}; ///< Alive until the frame is drawn.
    Barrier barrier_;
    std::vector<Flame> flames_;
    std::vector<Spark> sparks_;
    std::vector<Chunk> chunks_;
    std::vector<Smoke> smoke_;
    std::vector<Wake> wakes_;
    std::vector<Slash> slashes_;
    std::vector<Track> tracks_;
    std::vector<Pit> pits_;
    std::vector<Jet> jets_;
    float pouring_ = 0.0f; ///< Seconds the jets still last.
    int nextWake_ = 1;
    std::mt19937 rng_{41u};
};

} // namespace nine
