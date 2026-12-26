#pragma once

#include "nu/math/math.hpp"
#include "nu/render/culling.hpp"
#include "nu/render/vulkan_device.hpp"

#include <span>
#include <vector>

namespace nu {

struct Vertex {
    Vec3 position;
    Vec3 normal;
    Vec2 uv;
    Vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
    Vec4 tangent{1.0f, 0.0f, 0.0f, 1.0f}; // xyz + handedness (MikkTSpace)
};

/// Second vertex stream (binding 1) for GPU skinning: four joint indices + weights per vertex.
/// Must match the skinned vertex input in shaders/mesh.slang (locations 5 and 6).
struct VertexSkin {
    uint16_t joints[4]{};
    Vec4 weights{1.0f, 0.0f, 0.0f, 0.0f};
};
static_assert(sizeof(VertexSkin) == 24, "VertexSkin layout is shared with the skinned pipeline");

/// The same surface with fewer triangles, for when it is too far away to tell.
struct MeshLod {
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    float error = 0.0f; ///< Metres (of the mesh) the surface strays from the full one.
};

/// A run of a mesh's triangles that lie close together, so parts out of view can be skipped.
struct MeshChunk {
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    Bounds bounds{};
    std::vector<MeshLod> lods{}; ///< Fine to coarse. Their rims are the chunk's own, so any two levels meet without a gap.
};

/// Reorders `indices` into spatial chunks of at most `maxTriangles`. Within a chunk triangles keep their order.
[[nodiscard]] std::vector<MeshChunk> splitIntoChunks(const std::vector<Vertex>& vertices,
                                                     std::vector<uint32_t>& indices, uint32_t maxTriangles);
/// Appends coarser versions of each chunk, and of the whole mesh (returned, fine to coarse), to `indices`.
[[nodiscard]] std::vector<MeshLod> appendLods(const std::vector<Vertex>& vertices, std::vector<uint32_t>& indices,
                                              std::vector<MeshChunk>& chunks);
/// Per joint: the box around the vertices it moves (bind pose). Empty for joints without any.
[[nodiscard]] std::vector<Bounds> jointBounds(const std::vector<Vertex>& vertices, const std::vector<VertexSkin>& skin);

struct GpuMesh {
    AllocatedBuffer vertexBuffer{};
    AllocatedBuffer indexBuffer{};
    AllocatedBuffer skinBuffer{}; ///< Optional VertexSkin stream (skinned meshes only).
    /// For depth-only passes: positions alone, and the same triangles with vertices that differ only in
    /// their other attributes shared. A quarter of the data to read, fewer vertices to transform.
    AllocatedBuffer positionBuffer{};
    AllocatedBuffer depthIndexBuffer{};
    uint32_t indexCount = 0;         ///< Of the full mesh; the coarser versions follow in the same buffers.
    uint32_t vertexCount = 0;
    uint32_t id = 0;                 ///< Never reused, unlike an address.
    Bounds bounds{};                 ///< Bind pose.
    std::vector<MeshChunk> chunks{}; ///< Cover the full mesh. Skinned meshes have one.
    std::vector<MeshLod> lods{};     ///< Of the whole mesh: one draw, whatever the number of chunks.
    std::vector<Bounds> jointBounds{};

    [[nodiscard]] bool skinned() const { return skinBuffer.buffer != VK_NULL_HANDLE; }
};

struct MeshSource {
    const std::vector<Vertex>& vertices;
    const std::vector<uint32_t>& indices;
};

class MeshFactory {
public:
    MeshFactory(VulkanDevice& device, int framesInFlight) : device_(&device), framesInFlight_(framesInFlight) {}

    GpuMesh create(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
    /// create() for each, prepared side by side: the way to load many or big meshes.
    std::vector<GpuMesh> createAll(std::span<const MeshSource> sources);
    /// Like create(), plus a VertexSkin stream (one entry per vertex) for the skinned pipeline.
    GpuMesh createSkinned(const std::vector<Vertex>& vertices, const std::vector<VertexSkin>& skin,
                          const std::vector<uint32_t>& indices);
    /// Safe at any time, also mid-frame: the buffers are freed once no frame can use them.
    void destroy(GpuMesh& mesh);

    [[nodiscard]] GpuMesh createTriangle();
    [[nodiscard]] GpuMesh createCube(float size = 1.0f);
    [[nodiscard]] GpuMesh createPlane(float size = 20.0f, int subdivisions = 1);
    [[nodiscard]] GpuMesh createCapsule(float radius = 0.4f, float halfHeight = 0.5f, int segments = 12);
    /// Capped cylinder (cone/frustum when radii differ), centred on the origin along Y.
    [[nodiscard]] GpuMesh createCylinder(float radiusBottom = 0.5f, float radiusTop = 0.5f, float height = 1.0f,
                                         int segments = 16);

private:
    /// All that needs no GPU.
    struct Prepared {
        GpuMesh mesh{}; ///< Without buffers.
        std::vector<uint32_t> indices, depthIndices;
        std::vector<Vec3> positions;
    };
    static Prepared prepare(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& fullMesh,
                            const std::vector<VertexSkin>& skin);
    GpuMesh upload(const std::vector<Vertex>& vertices, const std::vector<VertexSkin>& skin, const Prepared& prepared);
    AllocatedBuffer uploadBuffer(const void* data, size_t bytes, VkBufferUsageFlags usage);

    VulkanDevice* device_ = nullptr;
    uint32_t nextId_ = 1;
    int framesInFlight_ = 1;
};

} // namespace nu
