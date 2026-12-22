#pragma once

#include "nu/render/mesh.hpp"

#include <span>
#include <vector>

namespace nine {

/// How a dressed stone is shaped (all lengths in the builder's units).
struct BlockStyle {
    int seed = 0;          ///< Picks its texture offset, wear and settling.
    float bevel = 0.03f;   ///< Worn arrises; corners vary from this up to a few times it.
    float chip = 1.0f;     ///< How uneven the corners are (0 = all alike).
    float jitter = 0.008f; ///< Corners out of true.
    float wet = 0.0f;      ///< 0 dry .. 1 standing water (kMapSurface).
    bool bottom = false;   ///< Build the underside too (blocks lying loose).
};

/// Mesh builder for merged procedural scenery (one draw for many slabs / rocks). Every face gets
/// texture coordinates in metres, so all scenery shares one texel density.
struct MeshBuilder {
    std::vector<nu::Vertex> verts;
    std::vector<uint32_t> indices;
    float tile = 2.0f; ///< Metres one texture tile covers (EnvArt::tileSize).
    float unit = 1.0f; ///< Metres per builder unit (kArenaScaleV2 for v1-authored scenery).

    /// Unit cube (centred, size 1) transformed by `m`, flat-shaded, vertex-coloured.
    void box(const nu::Mat4& m, const nu::Vec3& color);
    /// Quad a-b-c-d (counter-clockwise seen from the front), one normal.
    void quad(const nu::Vec3& a, const nu::Vec3& b, const nu::Vec3& c, const nu::Vec3& d, const nu::Vec3& color,
              float wet = 0.0f);
    /// A worn stone block of `size`, centred on `m` (which must not scale).
    void block(const nu::Mat4& m, const nu::Vec3& size, const nu::Vec3& color, const BlockStyle& style);
    /// A flagstone: convex outline (x, z) with a worn edge, top at `top` (plus `tilt` per unit x / z).
    void slab(std::span<const nu::Vec2> outline, float top, nu::Vec2 tilt, float thickness, const nu::Vec3& color,
              const BlockStyle& style);
    /// A small angular stone (20 faces) about 1 unit across, transformed by `m`.
    void stone(const nu::Mat4& m, const nu::Vec3& color, int seed, float wet = 0.0f);
    /// Another mesh, transformed and tinted.
    void append(const std::vector<nu::Vertex>& v, const std::vector<uint32_t>& i, const nu::Mat4& m,
                const nu::Vec3& tint, float wet = 0.0f);
    [[nodiscard]] bool empty() const { return indices.empty(); }

private:
    /// Adds a vertex whose texture runs along `t` (u) and n x t (up).
    uint32_t vertex(const nu::Vec3& p, const nu::Vec3& n, const nu::Vec3& face, const nu::Vec3& t, nu::Vec2 shift,
                    const nu::Vec4& color);
};

/// Direction texture u runs in on a face with normal `n` (upright textures on walls).
[[nodiscard]] nu::Vec3 faceTangent(const nu::Vec3& n);

} // namespace nine
