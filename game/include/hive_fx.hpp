#pragma once

#include "terrain.hpp"

#include "nu/render/mesh.hpp"
#include "nu/render/render_scene.hpp"

#include <array>
#include <random>
#include <vector>

namespace nine {

/// What a nest and its swarmers are made of when it comes out of them, presentation only: bile, and bits of pale flesh.
/// It flies, lands, lies there wet and dries up.
class HiveFx {
public:
    void create(nu::MeshFactory& factory);
    void destroy(nu::MeshFactory& meshes);
    void reset() { bits_.clear(); }

    /// `count` drops thrown along `dir` at about `speed`; `flesh` 0..1 is the part of them that is flesh, `size` in metres.
    void spray(const nu::Vec3& at, const nu::Vec3& dir, float speed, int count, float flesh, float size);
    void update(float dt, const Terrain& ground);
    /// `back`: seconds before the last tick this frame shows.
    void appendDraws(float back, std::vector<nu::DrawItem>& out) const;

private:
    struct Bit {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        nu::Vec3 axis{0.0f, 1.0f, 0.0f};
        float turn = 0.0f;
        float spin = 0.0f;
        float age = 0.0f;
        float lifetime = 4.0f;
        float size = 0.03f;
        float lies = -1.0f; ///< Seconds since it landed; < 0: in the air.
        bool flesh = false;
        int shape = 0;
    };
    [[nodiscard]] float unit() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_); }
    [[nodiscard]] nu::Vec3 scatter();

    std::array<nu::GpuMesh, 3> blobs_{};
    std::vector<Bit> bits_;
    std::mt19937 rng_{23u};
};

} // namespace nine
