#pragma once

#include "terrain.hpp"

#include "nu/render/mesh.hpp"
#include "nu/render/render_scene.hpp"

#include <array>
#include <random>
#include <vector>

namespace nine {

/// What runs out of a walking sludge (LORE.md): thick, yellow-brown bile. Presentation only.
class BileFx {
public:
    void create(nu::MeshFactory& factory);
    void destroy(nu::MeshFactory& meshes);
    void reset();

    /// A thread of it lets go and falls.
    void drip(const nu::Vec3& at, float size = 0.03f);
    /// Something hits something: `size` 1 is a blow of its tentacle. `stays`: it leaves a puddle on the surface.
    void splash(const nu::Vec3& at, const nu::Vec3& normal, float size, bool stays);
    /// It lands: a ring of it thrown outwards over the ground.
    void burst(const nu::Vec3& ground, float radius, const Terrain& terrain);
    /// It runs out of what is left of it, for `seconds`.
    void puddle(const nu::Vec3& ground, float radius, float spread, float seconds);

    void update(float dt, const Terrain& ground);
    /// `back`: seconds before the last tick this frame shows.
    void appendDraws(float back, std::vector<nu::DrawItem>& out) const;

private:
    struct Drop {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        float age = 0.0f;
        float size = 0.05f;
        float turn = 0.0f;
        int shape = 0;
    };
    struct Puddle {
        nu::Vec3 position{0.0f};
        nu::Vec3 normal{0.0f, 1.0f, 0.0f};
        float radius = 0.3f;
        float turn = 0.0f;
        float spread = 0.2f; ///< Seconds it takes to run out.
        float age = 0.0f;
        float lifetime = 7.0f;
        float seed = 0.0f;
    };

    void add(const Drop& drop);
    void add(const Puddle& puddle);
    [[nodiscard]] float unit() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_); }
    [[nodiscard]] nu::Vec3 scatter(); ///< Random, each axis -1..1.

    std::array<nu::GpuMesh, 3> drops_{};
    nu::GpuMesh plane_{};
    std::vector<Drop> falling_;
    std::vector<Puddle> lying_;
    std::mt19937 rng_{23u};
};

} // namespace nine
