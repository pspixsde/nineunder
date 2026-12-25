#pragma once

// What a dead weight does to the ground it lands on (presentation only): the dust it drives out from under itself,
// and the grit and chips of stone it throws up. No fire and no light. The Brute's coffin.

#include "arena_fx.hpp"
#include "terrain.hpp"

#include "nu/render/mesh.hpp"

#include <random>
#include <span>
#include <vector>

namespace nine {

class ImpactFx {
public:
    void reset();
    void update(float dt);

    /// Something long comes down flat, from `head` to `foot` (on the ground), `halfWidth` to either side of that line.
    void slam(const nu::Vec3& head, const nu::Vec3& foot, float halfWidth, const Terrain& terrain);

    /// `rocks`: the stones it throws (AbilityFx::rocks). `back`: seconds from the last tick back to the moment drawn.
    void appendDraws(const SpriteView& view, std::span<const nu::GpuMesh> rocks, float back, std::vector<nu::DrawItem>& out) const;

private:
    struct Dust {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        float age = 0.0f;
        float lifetime = 1.0f;
        float from = 0.5f; ///< How wide it starts...
        float to = 1.6f;   ///< ...and ends.
        float tall = 0.7f; ///< Height, of its width.
        float density = 0.6f;
        float seed = 0.0f;
    };
    struct Grit {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        float age = 0.0f;
        float lifetime = 0.8f;
        float size = 0.03f;
        float shade = 0.2f; ///< Dark earth to pale dust.
        float floor = 0.0f;
    };
    struct Chip {
        nu::Vec3 position{0.0f};
        nu::Vec3 velocity{0.0f};
        nu::Vec3 axis{0.0f, 1.0f, 0.0f};
        nu::Vec3 shape{1.0f};
        float angle = 0.0f;
        float spin = 0.0f;
        float age = 0.0f;
        float lifetime = 1.5f;
        float size = 0.05f;
        float floor = 0.0f;
        int rock = 0;
    };

    [[nodiscard]] float unit() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng_); }
    [[nodiscard]] float spread() { return 2.0f * unit() - 1.0f; }

    std::vector<Dust> dust_;
    std::vector<Grit> grit_;
    std::vector<Chip> chips_;
    std::mt19937 rng_{67u};
};

} // namespace nine
