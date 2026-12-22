#pragma once

#include "nu/math/math.hpp"
#include "nu/render/vulkan_device.hpp"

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

struct GpuMesh {
    AllocatedBuffer vertexBuffer{};
    AllocatedBuffer indexBuffer{};
    AllocatedBuffer skinBuffer{}; ///< Optional VertexSkin stream (skinned meshes only).
    uint32_t indexCount = 0;
    uint32_t vertexCount = 0;

    [[nodiscard]] bool skinned() const { return skinBuffer.buffer != VK_NULL_HANDLE; }
};

class MeshFactory {
public:
    MeshFactory(VulkanDevice& device, int framesInFlight) : device_(&device), framesInFlight_(framesInFlight) {}

    GpuMesh create(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices);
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
    VulkanDevice* device_ = nullptr;
    int framesInFlight_ = 1;
};

} // namespace nu
