#pragma once

#include "mesh_builder.hpp"
#include "surface.hpp"

#include "nu/physics/physics_world.hpp"
#include "nu/render/renderer.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace nine {

/// Surfaces the arena is built from (assets/textures/env, made by assets/source/env/textures.py).
enum class EnvMat : uint8_t { Limestone, Rubble, Mud, Slate, Rock, Wood, Iron, Plaster, Bone, Glow, Clay, Flesh, Ice, Count };
inline constexpr size_t kEnvMatCount = static_cast<size_t>(EnvMat::Count);

/// Metres one texture tile covers. Must match TILE in assets/source/env/kit_lib.py.
[[nodiscard]] float envTileSize(EnvMat mat);

/// One builder per surface: scenery of many materials, merged into one draw each.
struct SceneBuilder {
    std::array<MeshBuilder, kEnvMatCount> parts;

    /// `unit`: metres per authored unit (kArenaScaleV2 for v1 scenery).
    explicit SceneBuilder(float unit = 1.0f);
    [[nodiscard]] MeshBuilder& operator[](EnvMat m) { return parts[static_cast<size_t>(m)]; }
};

/// Meshes built at run time; draws point into it, so addresses must stay put (hence the deque).
struct MeshPool {
    std::deque<nu::GpuMesh> meshes;

    [[nodiscard]] const nu::GpuMesh* add(nu::MeshFactory& factory, const MeshBuilder& builder);
    void destroy(nu::MeshFactory& factory);
};

/// The arena's shared art: surface materials and the model kit (assets/models/env/arena_*.glb,
/// built by assets/source/env/kit.py). Kit pieces are named; each may use several surfaces.
class EnvArt {
public:
    void load(nu::Renderer& renderer);
    void destroy(nu::Renderer& renderer);

    /// Gives a draw the surface's textures and shading.
    void dress(nu::DrawItem& draw, EnvMat mat) const;
    /// Appends a kit piece. Returns false when the kit has no such piece.
    bool append(std::string_view piece, const nu::Mat4& transform, std::vector<nu::DrawItem>& out,
                const nu::Vec4& highlight = nu::Vec4{0.0f}, bool castShadow = true) const;
    /// Merges a scatter piece (arena_ruins.glb: rocks, rubble, blocks, posts, grass) into builders.
    bool merge(std::string_view piece, const nu::Mat4& transform, SceneBuilder& out,
               const nu::Vec3& tint = nu::Vec3{1.0f}, float wet = 0.0f) const;
    /// Uploads every used builder and appends its draws, one per surface and square (kTileMetres).
    void upload(nu::MeshFactory& factory, const SceneBuilder& scene, MeshPool& pool, std::vector<nu::DrawItem>& out,
                bool castShadow = true) const;

    /// Makes shots hit a kit piece, triangle for triangle (BodyUse::Shots; nothing walks into it).
    /// Returns false when the kit has no such piece.
    /// `object`: the map object it belongs to (surface.hpp).
    bool addShotBodies(std::string_view piece, const nu::Vec3& at, const nu::Quat& turn, float scale, nu::PhysicsWorld& physics,
                       std::vector<nu::PhysicsBodyId>* bodies = nullptr, size_t object = kNoObject) const;

    /// One part a breakable piece flies apart into (kit pieces `<piece>_shard_<k>`, `<piece>_ember_<k>`).
    struct Shard {
        std::string name;
        nu::Vec3 center{0.0f}; ///< Of its bounds, in the piece's space (where it sat before).
        nu::Vec3 half{0.0f};
        bool ember = false; ///< Burning coal.
        nu::DebrisShapePtr shape; ///< Cages only: they come down as solid pieces that hit each other.
    };
    /// Empty for what does not break. The addresses stay valid until destroy().
    [[nodiscard]] const std::vector<Shard>& shards(std::string_view piece) const;

    /// A camera-facing quad, 1 x 1, centred, uv (0,0) top left: for the procedural sprites.
    [[nodiscard]] const nu::GpuMesh* sprite() const { return &sprite_; }
    /// A sphere seen from inside, radius 1 (the cloud dome).
    [[nodiscard]] const nu::GpuMesh* dome() const { return &dome_; }

private:
    struct Part {
        nu::GpuMesh mesh;
        EnvMat mat = EnvMat::Limestone;
        std::vector<nu::Vertex> verts; ///< Kept only for scatter pieces (merge).
        std::vector<uint32_t> indices;
        nu::CollisionMeshPtr shotMesh; ///< Null for what shots pass (grass, glowing runes).
    };
    std::map<std::string, std::vector<Part>, std::less<>> pieces_;
    std::map<std::string, std::vector<Shard>, std::less<>> shards_;
    std::array<VkDescriptorSet, kEnvMatCount> sets_{};
    std::vector<nu::AllocatedImage> images_;
    nu::GpuMesh sprite_{};
    nu::GpuMesh dome_{};
};

/// Scenery is uploaded in squares of this size, so that what is far off or behind him costs nothing.
inline constexpr float kTileMetres = 40.0f;
/// `mesh` cut into such squares (world units).
[[nodiscard]] std::vector<MeshBuilder> inTiles(const MeshBuilder& mesh, float metres);

/// The same for merged scenery: one body per surface. `scale`: metres per unit of its vertices.
void addShotBodies(const SceneBuilder& scene, float scale, nu::PhysicsWorld& physics,
                   std::vector<nu::PhysicsBodyId>* bodies = nullptr, BodyUse use = BodyUse::Shots);

} // namespace nine
