#pragma once

// What Scoriath's fire does outside his body (presentation only): his shots and the wake they drag, the
// burst where they land, the ground his slide tears open, and the eruption of the ultimate.
// Fire on his body: body_fire.hpp. What burns and hurts: ScorchZone and Projectile in game_app.hpp.

#include "arena_fx.hpp"

#include "nu/render/mesh.hpp"

#include <array>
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

    /// A new shot leaves a claw at `at`; returns the id its wake is extended with. `power` 1 = a fireball.
    int launch(const nu::Vec3& at, const nu::Vec3& direction, const nu::Vec3& carried, float power);
    /// The shot has come to `at`.
    void extendWake(int id, const nu::Vec3& at);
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
    };
    struct Smoke {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        float age = 0.0f;
        float lifetime = 1.0f;
        float size = 0.6f;
        float density = 0.5f;
        float seed = 0.0f;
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
    nu::GpuMesh sheath_{};
    std::vector<Flame> flames_;
    std::vector<Spark> sparks_;
    std::vector<Chunk> chunks_;
    std::vector<Smoke> smoke_;
    std::vector<Wake> wakes_;
    std::vector<Track> tracks_;
    std::vector<Pit> pits_;
    std::vector<Jet> jets_;
    float pouring_ = 0.0f; ///< Seconds the jets still last.
    int nextWake_ = 1;
    std::mt19937 rng_{41u};
};

} // namespace nine
