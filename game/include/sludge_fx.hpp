#pragma once

#include "terrain.hpp"

#include "nu/render/mesh.hpp"
#include "nu/render/render_scene.hpp"

#include <array>
#include <random>
#include <vector>

namespace nine {

/// What an Imp has instead of insides (LORE.md, Enemy types), presentation only: the black sludge it retches,
/// the gobbets and bits of gut that fly off it, and the splats they leave. Look: kMapSludge.
class SludgeFx {
public:
    void create(nu::MeshFactory& factory);
    void destroy(nu::MeshFactory& meshes);
    void reset();

    /// It comes up: a burst out of the mouth at `at`, along `dir`.
    void retch(const nu::Vec3& at, const nu::Vec3& dir);
    /// Runs from the mouth for `dt` while it heaves; `heave` 0..1 is how far along it is.
    void drool(const nu::Vec3& at, const nu::Vec3& dir, float heave, float dt);
    /// Drops falling off a shot in flight. `tail`: where its tail ends.
    void shed(const nu::Vec3& tail, const nu::Vec3& velocity, float dt);
    /// A shot strikes a surface (`splat`: and stays on it) or a body.
    void splash(const nu::Vec3& at, const nu::Vec3& normal, bool splat);

    void update(float dt, const Terrain& ground);
    /// The shot itself: `at` moving with `velocity`, `travelled` metres out of the mouth.
    void appendShot(const nu::Vec3& at, const nu::Vec3& velocity, float travelled, float seed,
                    std::vector<nu::DrawItem>& out) const;
    /// `back`: seconds before the last tick this frame shows.
    void appendDraws(float back, std::vector<nu::DrawItem>& out) const;

private:
    /// A gobbet, or a piece of gut (`gut` >= 0: which one). Lands and lies there.
    struct Drop {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        nu::Vec3 axis{0.0f, 1.0f, 0.0f}; ///< It tumbles about this ...
        float turn = 0.0f;               ///< ... so far, radians ...
        float spin = 0.0f;               ///< ... at this rate.
        float age = 0.0f;
        float lifetime = 2.0f;
        float size = 0.05f;
        int gut = -1;
        int shape = 0;
        bool landed = false;
    };
    struct Splat {
        nu::Vec3 position{0.0f};
        nu::Vec3 normal{0.0f, 1.0f, 0.0f};
        float radius = 0.7f;
        float turn = 0.0f;
        float seed = 0.0f;
        float age = 0.0f;
        float lifetime = 8.0f;
    };

    void add(const Drop& drop);
    void add(const Splat& splat);
    [[nodiscard]] float unit() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_); }
    [[nodiscard]] nu::Vec3 scatter(); ///< Random, each axis -1..1.

    nu::GpuMesh box_{};
    nu::GpuMesh plane_{};
    std::array<nu::GpuMesh, 3> gobbets_{};
    std::array<nu::GpuMesh, 3> guts_{};
    std::vector<Drop> drops_;
    std::vector<Splat> splats_;
    float droolDue_ = 0.0f;
    float shedDue_ = 0.0f;
    std::mt19937 rng_{11u};
};

} // namespace nine
