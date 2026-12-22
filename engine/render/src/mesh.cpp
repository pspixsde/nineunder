#include "nu/render/mesh.hpp"

#include <meshoptimizer.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <utility>

namespace nu {

namespace {

/// Small enough to cull tightly, large enough that a chunk is worth a draw call.
constexpr uint32_t kChunkTriangles = 4096;

} // namespace

std::vector<MeshChunk> splitIntoChunks(const std::vector<Vertex>& vertices, std::vector<uint32_t>& indices,
                                       uint32_t maxTriangles) {
    struct Triangle {
        uint32_t index;
        Vec3 center;
    };
    const auto count = static_cast<uint32_t>(indices.size() / 3);
    std::vector<Triangle> tris(count);
    for (uint32_t t = 0; t < count; ++t) {
        const uint32_t* v = &indices[static_cast<size_t>(t) * 3];
        tris[t] = {t, (vertices[v[0]].position + vertices[v[1]].position + vertices[v[2]].position) / 3.0f};
    }

    const std::vector<uint32_t> source = indices;
    std::vector<MeshChunk> chunks;
    // Halve along the longest side until each part is small enough.
    const auto split = [&](const auto& self, uint32_t first, uint32_t last) -> void {
        const auto begin = tris.begin() + first;
        const auto end = tris.begin() + last;
        if (last - first > maxTriangles) {
            Bounds centers;
            for (auto it = begin; it != end; ++it) {
                centers.add(it->center);
            }
            const Vec3 size = centers.max - centers.min;
            const int axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
            const uint32_t middle = first + (last - first) / 2;
            std::nth_element(begin, tris.begin() + middle, end, [axis](const Triangle& a, const Triangle& b) {
                return std::pair{a.center[axis], a.index} < std::pair{b.center[axis], b.index};
            });
            self(self, first, middle);
            self(self, middle, last);
            return;
        }
        std::sort(begin, end, [](const Triangle& a, const Triangle& b) { return a.index < b.index; });
        MeshChunk chunk{first * 3, (last - first) * 3, {}};
        for (uint32_t t = first; t < last; ++t) {
            for (uint32_t k = 0; k < 3; ++k) {
                const uint32_t v = source[static_cast<size_t>(tris[t].index) * 3 + k];
                indices[static_cast<size_t>(t) * 3 + k] = v;
                chunk.bounds.add(vertices[v].position);
            }
        }
        chunks.push_back(chunk);
    };
    if (count > 0) {
        split(split, 0, count);
    }
    return chunks;
}

std::vector<Bounds> jointBounds(const std::vector<Vertex>& vertices, const std::vector<VertexSkin>& skin) {
    std::vector<Bounds> result;
    for (size_t v = 0; v < std::min(vertices.size(), skin.size()); ++v) {
        for (int k = 0; k < 4; ++k) {
            const uint16_t joint = skin[v].joints[k];
            if (skin[v].weights[k] <= 0.0f) {
                continue;
            }
            if (joint >= result.size()) {
                result.resize(static_cast<size_t>(joint) + 1);
            }
            result[joint].add(vertices[v].position);
        }
    }
    return result;
}

GpuMesh MeshFactory::create(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
    std::vector<uint32_t> ordered = indices;
    std::vector<MeshChunk> chunks = splitIntoChunks(vertices, ordered, kChunkTriangles);
    return upload(vertices, ordered, {}, std::move(chunks));
}

GpuMesh MeshFactory::createSkinned(const std::vector<Vertex>& vertices, const std::vector<VertexSkin>& skin,
                                   const std::vector<uint32_t>& indices) {
    // Malformed skin data: draw it static rather than read past the stream.
    const bool valid = skin.size() == vertices.size();
    return upload(vertices, indices, valid ? skin : std::vector<VertexSkin>{},
                  {{0, static_cast<uint32_t>(indices.size()), {}}});
}

AllocatedBuffer MeshFactory::uploadBuffer(const void* data, size_t bytes, VkBufferUsageFlags usage) {
    AllocatedBuffer buffer = device_->createBuffer(bytes, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                                   VMA_MEMORY_USAGE_AUTO,
                                                   VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                                                       VMA_ALLOCATION_CREATE_MAPPED_BIT);
    std::memcpy(buffer.info.pMappedData, data, bytes);
    return buffer;
}

GpuMesh MeshFactory::upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices,
                            const std::vector<VertexSkin>& skin, std::vector<MeshChunk> chunks) {
    GpuMesh mesh{};
    mesh.id = nextId_++;
    mesh.vertexCount = static_cast<uint32_t>(vertices.size());
    mesh.indexCount = static_cast<uint32_t>(indices.size());
    std::vector<Vec3> positions;
    positions.reserve(vertices.size());
    for (const Vertex& v : vertices) {
        mesh.bounds.add(v.position);
        positions.push_back(v.position);
    }
    mesh.chunks = std::move(chunks);
    if (!skin.empty()) {
        mesh.jointBounds = nu::jointBounds(vertices, skin);
        mesh.chunks.front().bounds = mesh.bounds;
        mesh.skinBuffer = uploadBuffer(skin.data(), sizeof(VertexSkin) * skin.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    }

    // Depth passes don't care about the order of triangles, so theirs are sorted for the vertex cache.
    std::vector<uint32_t> depthIndices(indices.size());
    const std::array<meshopt_Stream, 2> streams{{{positions.data(), sizeof(Vec3), sizeof(Vec3)},
                                                 {skin.data(), sizeof(VertexSkin), sizeof(VertexSkin)}}};
    meshopt_generateShadowIndexBufferMulti(depthIndices.data(), indices.data(), indices.size(), vertices.size(),
                                           streams.data(), skin.empty() ? 1 : 2);
    for (const MeshChunk& chunk : mesh.chunks) {
        uint32_t* first = depthIndices.data() + chunk.firstIndex;
        meshopt_optimizeVertexCache(first, first, chunk.indexCount, vertices.size());
    }

    mesh.vertexBuffer = uploadBuffer(vertices.data(), sizeof(Vertex) * vertices.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    mesh.indexBuffer = uploadBuffer(indices.data(), sizeof(uint32_t) * indices.size(), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    mesh.positionBuffer = uploadBuffer(positions.data(), sizeof(Vec3) * positions.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    mesh.depthIndexBuffer = uploadBuffer(depthIndices.data(), sizeof(uint32_t) * depthIndices.size(),
                                         VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    return mesh;
}

void MeshFactory::destroy(GpuMesh& mesh) {
    device_->retireBuffer(mesh.vertexBuffer, framesInFlight_);
    device_->retireBuffer(mesh.indexBuffer, framesInFlight_);
    device_->retireBuffer(mesh.skinBuffer, framesInFlight_);
    device_->retireBuffer(mesh.positionBuffer, framesInFlight_);
    device_->retireBuffer(mesh.depthIndexBuffer, framesInFlight_);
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
