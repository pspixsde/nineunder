#include "nu/render/mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace nu {

GpuMesh MeshFactory::create(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
    GpuMesh mesh{};
    mesh.vertexCount = static_cast<uint32_t>(vertices.size());
    mesh.indexCount = static_cast<uint32_t>(indices.size());

    const VkDeviceSize vSize = sizeof(Vertex) * vertices.size();
    const VkDeviceSize iSize = sizeof(uint32_t) * indices.size();

    mesh.vertexBuffer = device_->createBuffer(vSize,
                                              VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                              VMA_MEMORY_USAGE_AUTO,
                                              VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                                  VMA_ALLOCATION_CREATE_MAPPED_BIT);
    std::memcpy(mesh.vertexBuffer.info.pMappedData, vertices.data(), static_cast<size_t>(vSize));

    mesh.indexBuffer = device_->createBuffer(iSize,
                                             VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                             VMA_MEMORY_USAGE_AUTO,
                                             VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                                 VMA_ALLOCATION_CREATE_MAPPED_BIT);
    std::memcpy(mesh.indexBuffer.info.pMappedData, indices.data(), static_cast<size_t>(iSize));

    return mesh;
}

GpuMesh MeshFactory::createSkinned(const std::vector<Vertex>& vertices, const std::vector<VertexSkin>& skin,
                                   const std::vector<uint32_t>& indices) {
    GpuMesh mesh = create(vertices, indices);
    if (skin.size() != vertices.size() || skin.empty()) {
        return mesh; // malformed skin data: draw it static rather than read past the stream
    }
    const VkDeviceSize sSize = sizeof(VertexSkin) * skin.size();
    mesh.skinBuffer = device_->createBuffer(sSize,
                                            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                            VMA_MEMORY_USAGE_AUTO,
                                            VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                                VMA_ALLOCATION_CREATE_MAPPED_BIT);
    std::memcpy(mesh.skinBuffer.info.pMappedData, skin.data(), static_cast<size_t>(sSize));
    return mesh;
}

void MeshFactory::destroy(GpuMesh& mesh) {
    device_->retireBuffer(mesh.vertexBuffer, framesInFlight_);
    device_->retireBuffer(mesh.indexBuffer, framesInFlight_);
    device_->retireBuffer(mesh.skinBuffer, framesInFlight_);
    mesh = {};
}

GpuMesh MeshFactory::createTriangle() {
    const std::vector<Vertex> verts = {
        {{-0.8f, -0.8f, 0.0f}, {0, 0, 1}, {0, 0}, {1, 0.2f, 0.2f, 1}},
        {{0.8f, -0.8f, 0.0f}, {0, 0, 1}, {1, 0}, {0.2f, 1, 0.2f, 1}},
        {{0.0f, 0.8f, 0.0f}, {0, 0, 1}, {0.5f, 1}, {0.2f, 0.4f, 1, 1}},
    };
    const std::vector<uint32_t> indices = {0, 1, 2};
    return create(verts, indices);
}

GpuMesh MeshFactory::createCube(float size) {
    const float h = size * 0.5f;
    std::vector<Vertex> v;
    std::vector<uint32_t> idx;

    auto addFace = [&](Vec3 n, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec4 color) {
        const uint32_t base = static_cast<uint32_t>(v.size());
        v.push_back({a, n, {0, 0}, color});
        v.push_back({b, n, {1, 0}, color});
        v.push_back({c, n, {1, 1}, color});
        v.push_back({d, n, {0, 1}, color});
        idx.push_back(base + 0);
        idx.push_back(base + 1);
        idx.push_back(base + 2);
        idx.push_back(base + 0);
        idx.push_back(base + 2);
        idx.push_back(base + 3);
    };

    const Vec4 col{0.65f, 0.66f, 0.7f, 1.0f};
    addFace({0, 0, 1}, {-h, -h, h}, {h, -h, h}, {h, h, h}, {-h, h, h}, col);
    addFace({0, 0, -1}, {h, -h, -h}, {-h, -h, -h}, {-h, h, -h}, {h, h, -h}, col);
    addFace({0, 1, 0}, {-h, h, h}, {h, h, h}, {h, h, -h}, {-h, h, -h}, col);
    addFace({0, -1, 0}, {-h, -h, -h}, {h, -h, -h}, {h, -h, h}, {-h, -h, h}, col);
    addFace({1, 0, 0}, {h, -h, h}, {h, -h, -h}, {h, h, -h}, {h, h, h}, col);
    addFace({-1, 0, 0}, {-h, -h, -h}, {-h, -h, h}, {-h, h, h}, {-h, h, -h}, col);

    return create(v, idx);
}

GpuMesh MeshFactory::createPlane(float size, int subdivisions) {
    std::vector<Vertex> verts;
    std::vector<uint32_t> indices;
    const int n = std::max(1, subdivisions);
    const float step = size / static_cast<float>(n);
    const float origin = -size * 0.5f;

    for (int y = 0; y <= n; ++y) {
        for (int x = 0; x <= n; ++x) {
            Vertex vert{};
            vert.position = {origin + x * step, 0.0f, origin + y * step};
            vert.normal = {0, 1, 0};
            vert.uv = {static_cast<float>(x) / n, static_cast<float>(y) / n};
            vert.color = {0.45f, 0.47f, 0.5f, 1.0f};
            verts.push_back(vert);
        }
    }

    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            const uint32_t i0 = static_cast<uint32_t>(y * (n + 1) + x);
            const uint32_t i1 = i0 + 1;
            const uint32_t i2 = i0 + static_cast<uint32_t>(n + 1);
            const uint32_t i3 = i2 + 1;
            indices.push_back(i0);
            indices.push_back(i2);
            indices.push_back(i1);
            indices.push_back(i1);
            indices.push_back(i2);
            indices.push_back(i3);
        }
    }
    return create(verts, indices);
}

GpuMesh MeshFactory::createCapsule(float radius, float halfHeight, int segments) {
    // Approximate as a stretched UV sphere for graybox player.
    std::vector<Vertex> verts;
    std::vector<uint32_t> indices;
    const int stacks = segments;
    const int slices = segments * 2;

    for (int i = 0; i <= stacks; ++i) {
        const float v = static_cast<float>(i) / stacks;
        const float phi = v * 3.14159265f;
        for (int j = 0; j <= slices; ++j) {
            const float u = static_cast<float>(j) / slices;
            const float theta = u * 6.2831853f;
            Vec3 n{std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta)};
            Vec3 p = n * radius;
            p.y += (n.y >= 0.0f ? halfHeight : -halfHeight);
            verts.push_back({p, n, {u, v}, {0.75f, 0.35f, 0.3f, 1.0f}});
        }
    }

    for (int i = 0; i < stacks; ++i) {
        for (int j = 0; j < slices; ++j) {
            const uint32_t i0 = static_cast<uint32_t>(i * (slices + 1) + j);
            const uint32_t i1 = i0 + 1;
            const uint32_t i2 = i0 + static_cast<uint32_t>(slices + 1);
            const uint32_t i3 = i2 + 1;
            // Counter-clockwise seen from outside (front faces survive back-face culling).
            indices.push_back(i0);
            indices.push_back(i1);
            indices.push_back(i2);
            indices.push_back(i1);
            indices.push_back(i3);
            indices.push_back(i2);
        }
    }
    return create(verts, indices);
}

GpuMesh MeshFactory::createCylinder(float radiusBottom, float radiusTop, float height, int segments) {
    std::vector<Vertex> verts;
    std::vector<uint32_t> indices;
    const int n = std::max(3, segments);
    const float h = height * 0.5f;
    const Vec4 white{1.0f, 1.0f, 1.0f, 1.0f};

    // Emit a triangle wound counter-clockwise as seen from the side `outward` points to.
    const auto tri = [&](uint32_t a, uint32_t b, uint32_t c, const Vec3& outward) {
        const Vec3 face = glm::cross(verts[b].position - verts[a].position, verts[c].position - verts[a].position);
        if (glm::dot(face, outward) < 0.0f) {
            std::swap(b, c);
        }
        indices.push_back(a);
        indices.push_back(b);
        indices.push_back(c);
    };

    // Sides: separate ring vertices so the caps get hard edges.
    const float slope = (radiusBottom - radiusTop) / std::max(height, 1.0e-4f);
    for (int i = 0; i <= n; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(n);
        const float a = u * 6.2831853f;
        const float c = std::cos(a);
        const float sn = std::sin(a);
        const Vec3 normal = glm::normalize(Vec3{c, slope, sn});
        verts.push_back({{c * radiusBottom, -h, sn * radiusBottom}, normal, {u, 0.0f}, white});
        verts.push_back({{c * radiusTop, h, sn * radiusTop}, normal, {u, 1.0f}, white});
    }
    for (int i = 0; i < n; ++i) {
        const uint32_t b0 = static_cast<uint32_t>(i * 2);
        const uint32_t t0 = b0 + 1;
        const uint32_t b1 = b0 + 2;
        const uint32_t t1 = b0 + 3;
        const Vec3 outward = verts[b0].normal + verts[b1].normal;
        tri(b0, b1, t1, outward);
        tri(b0, t1, t0, outward);
    }

    // Caps (skipped for a radius of zero, i.e. a cone tip).
    const auto cap = [&](float y, float r, const Vec3& normal) {
        if (r <= 1.0e-4f) {
            return;
        }
        const uint32_t center = static_cast<uint32_t>(verts.size());
        verts.push_back({{0.0f, y, 0.0f}, normal, {0.5f, 0.5f}, white});
        for (int i = 0; i <= n; ++i) {
            const float a = static_cast<float>(i) / static_cast<float>(n) * 6.2831853f;
            verts.push_back({{std::cos(a) * r, y, std::sin(a) * r},
                             normal,
                             {0.5f + 0.5f * std::cos(a), 0.5f + 0.5f * std::sin(a)},
                             white});
        }
        for (int i = 0; i < n; ++i) {
            tri(center, center + 1 + static_cast<uint32_t>(i), center + 2 + static_cast<uint32_t>(i), normal);
        }
    };
    cap(h, radiusTop, Vec3{0.0f, 1.0f, 0.0f});
    cap(-h, radiusBottom, Vec3{0.0f, -1.0f, 0.0f});
    return create(verts, indices);
}

} // namespace nu
